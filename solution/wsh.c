#include "parser.h"
#include <stdlib.h>
#include <stdio.h>
#include <stdbool.h>
#include <unistd.h>
#include <sys/wait.h>
#include <string.h>

/* ================= VARIABLE SUB ================= */

char *get_variable(const char *var)
{
  char *val = getenv(var);
  if (!val)
    return "";
  return val;
}

/* ================= PATH RESOLVE ================= */

char *resolve_path(char *cmd)
{
  if (cmd[0] == '/')
    return strdup(cmd);

  char *path = getenv("PATH");
  if (!path)
    path = "/bin";

  char *copy = strdup(path);
  char *save = NULL;

  for (char *token = strtok_r(copy, ":", &save);
       token != NULL;
       token = strtok_r(NULL, ":", &save))
  {
    int len = strlen(token) + strlen(cmd) + 2;
    char *full = malloc(len);
    snprintf(full, len, "%s/%s", token, cmd);

    if (access(full, X_OK) == 0)
    {
      free(copy);
      return full;
    }
    free(full);
  }

  free(copy);
  return NULL;
}

/* ================= MAIN ================= */

int main(int argc, char **argv)
{
  if (argc > 2)
  {
    fprintf(stderr, "Usage: ../solution/wsh [file]\n");
    exit(1);
  }

  FILE *file = stdin;
  bool interactive = isatty(STDIN_FILENO);

  if (argc == 2)
  {
    interactive = false;
    file = fopen(argv[1], "r");
    if (!file)
    {
      perror("fopen");
      exit(1);
    }
  }

  char *line = NULL;
  size_t cap = 0;

  int last_status = 0;

  while (1)
  {
    if (interactive)
    {
      printf("wsh> ");
      fflush(stdout);
    }

    ssize_t nread = getline(&line, &cap, file);
    if (nread == -1)
      break;

    struct command_line *cls = parse_input(line);
    if (!cls)
      continue;

    for (int i = 0; i < cls->num_pipelines; i++)
    {
      struct pipeline *p = &cls->pipelines[i];
      char **argv = p->commands[0].argv;

      /* ===== PARENT BUILTINS ===== */

      if (p->num_commands == 1 && argv[0] &&
          strcmp(argv[0], "exit") == 0)
      {
        free_command_line(cls);
        free(line);
        if (!interactive)
          fclose(file);
        exit(0);
      }

      if (p->num_commands == 1 && argv[0] &&
          strcmp(argv[0], "cd") == 0)
      {
        char *target = argv[1];
        if (!target)
        {
          target = getenv("HOME");
          if (!target)
          {
            fprintf(stderr, "cd: HOME not set\n");
            last_status = 1;
            continue;
          }
        }

        if (chdir(target) != 0)
        {
          perror("cd");
          last_status = 1;
        }
        else
          last_status = 0;

        continue;
      }

      if (p->num_commands == 1 && argv[0] &&
          strcmp(argv[0], "env") == 0)
      {
        extern char **environ;
        int err = 0;

        if (!argv[1])
        {
          for (char **e = environ; *e; e++)
            printf("%s\n", *e);
        }
        else
        {
          for (int a = 1; argv[a]; a++)
          {
            char *eq = strchr(argv[a], '=');
            if (eq)
            {
              *eq = '\0';
              if (setenv(argv[a], eq + 1, 1) != 0)
              {
                perror("setenv");
                err = 1;
              }
              *eq = '=';
            }
            else
            {
              if (setenv(argv[a], "", 1) != 0)
              {
                perror("setenv");
                err = 1;
              }
            }
          }
        }

        last_status = err ? 1 : 0;
        continue;
      }

      /* ===== SINGLE COMMAND ===== */

      if (p->num_commands == 1)
      {
        pid_t pid = fork();
        if (pid < 0)
        {
          perror("fork");
          exit(1);
        }

        if (pid == 0)
        {
          if (!interactive)
            close(STDIN_FILENO);

          char *program = resolve_path(argv[0]);
          if (!program)
          {
            fprintf(stderr, "%s: Command not found\n", argv[0]);
            _exit(1);
          }

          execv(program, argv);

          free(program);
          fprintf(stderr, "%s: Command not found\n", argv[0]);
          _exit(1);
        }

        int status;
        waitpid(pid, &status, 0);

        if (WIFEXITED(status))
          last_status = WEXITSTATUS(status);
        else
          last_status = 1;
      }

      /* ===== PIPELINE ===== */

      else
      {
        int n = p->num_commands;
        int pipes[127][2];

        for (int i = 0; i < n - 1; i++)
        {
          if (pipe(pipes[i]) < 0)
          {
            perror("pipe");
            exit(1);
          }
        }

        pid_t last_pid = -1;

        for (int i = 0; i < n; i++)
        {
          pid_t pid = fork();
          if (pid < 0)
          {
            perror("fork");
            exit(1);
          }

          if (pid == 0)
          {
            if (!interactive)
              close(STDIN_FILENO);

            if (i > 0)
              dup2(pipes[i - 1][0], STDIN_FILENO);

            if (i < n - 1)
              dup2(pipes[i][1], STDOUT_FILENO);

            for (int j = 0; j < n - 1; j++)
            {
              close(pipes[j][0]);
              close(pipes[j][1]);
            }

            char **argv2 = p->commands[i].argv;

            /* builtins inside pipeline run in child */

            if (argv2[0] && strcmp(argv2[0], "env") == 0)
            {
              extern char **environ;
              for (char **e = environ; *e; e++)
                printf("%s\n", *e);

              fflush(stdout);
              _exit(0);
            }

            char *program = resolve_path(argv2[0]);
            if (!program)
            {
              fprintf(stderr, "%s: Command not found\n", argv2[0]);
              _exit(1);
            }

            execv(program, argv2);

            free(program);
            fprintf(stderr, "%s: Command not found\n", argv2[0]);
            _exit(1);
          }

          if (i == n - 1)
            last_pid = pid;
        }

        for (int i = 0; i < n - 1; i++)
        {
          close(pipes[i][0]);
          close(pipes[i][1]);
        }

        int status = 0;

        for (int i = 0; i < n; i++)
        {
          int s;
          pid_t w = wait(&s);
          if (w == last_pid)
            status = s;
        }

        if (WIFEXITED(status))
          last_status = WEXITSTATUS(status);
        else
          last_status = 1;
      }
    }

    free_command_line(cls);
  }

  free(line);
  if (!interactive)
    fclose(file);

  return last_status;
}
