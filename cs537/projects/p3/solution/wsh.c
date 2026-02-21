// Author:  Vojtech Aschenbrenner <asch@cs.wisc.edu>, Fall 2023
// Revised: John Shawger <shawgerj@cs.wisc.edu>, Spring 2024
// Revised: Vojtech Aschenbrenner <asch@cs.wisc.edu>, Fall 2024
// Revised: Leshna Balara <lbalara@cs.wisc.edu>, Spring 2025
// Revised: Pavan Thodima <thodima@cs.wisc.edu>, Spring 2026

#include "parser.h"
#include <stdlib.h>
#include <stdio.h>
#include <stdbool.h>
#include <unistd.h>
#include <sys/wait.h>
#include <string.h>
char *get_variable(const char *var)
{
  char *val = getenv(var); // get $HOME, $USER, $PATH, etc.
  if (!val)
    return "";
  return val;
}

char *resolve_path(char *cmd)
{
  if (cmd[0] == '/')
    return strdup(cmd);

  char *path = getenv("PATH"); // "/usr/local/bin:/usr/bin:/bin"
  if (!path)
    path = "/bin";

  char *copy = strdup(path);
  char *save = NULL;
  for (char *token = strtok_r(copy, ":", &save);
       token != NULL;
       token = strtok_r(NULL, ":", &save)) // the usage of token
  {
    int len = strlen(token) + strlen(cmd) + 2;
    char *location = malloc(len);

    // I use snprintf to avoid buffer overflow
    // snprintf is a safer version of sprintf cause it checks the length of the string and the buffer size
    snprintf(location, len, "%s/%s", token, cmd);
    if (access(location, X_OK) == 0)
    {
      free(copy);
      return location;
    }
    free(location);
  }

  free(copy);
  return NULL;
}

int shell_self_builtin(char **argv, bool is_child)
{
  if (!argv || !argv[0])
    return -1;

  /* ================== exit ================== */
  if (strcmp(argv[0], "exit") == 0)
  {
    if (is_child)
      return 0;
    exit(0);
  }

  /* ================== cd ================== */
  if (strcmp(argv[0], "cd") == 0)
  {
    if (is_child)
      return 0;

    char *target = argv[1];

    // if no target, use $HOME
    if (!target)
    {
      target = getenv("HOME");
      if (!target)
      {
        fprintf(stderr, "cd: HOME not set\n"); // test 10: HOME not set
        return 1;
      }
    }

    if (chdir(target) != 0)
    {
      perror("cd");
      return 1;
    }

    return 0;
  }

  /* ================== env ================== */
  if (strcmp(argv[0], "env") == 0)
  {
    extern char **environ;
    if (!argv[1]) // list all environment variables
    {
      for (char **e = environ; *e; e++)
        printf("%s\n", *e);
      return 0;
    }
    else if (argv[1])
    {
      for (int a = 1; argv[a]; a++)
      {
        char *eq = strchr(argv[a], '='); // find the = sign
        if (eq)
        {
          *eq = '\0';
          if (setenv(argv[a], eq + 1, 1) != 0)
          { // 1 means overwrite the variable if it already exists
            perror("setenv");
            *eq = '=';
            return 1;
          }
          *eq = '=';
        }
        else
        {
          if (setenv(argv[a], "", 1) != 0)
          {
            perror("setenv");
            return 1;
          }
        }
      }
    }
    return 0;
  }

  return -1;
}

int main(int argc, char **argv)
{
  if (argc > 2)
  {
    fprintf(stderr, "Usage: ../solution/wsh [file]\n"); // test 27: extra arguments
    exit(1);
  }

  FILE *file = stdin;
  bool interactive = isatty(STDIN_FILENO); // test 1: redirecting input from a file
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
      fflush(stdout); // force the output to be flushed
    }

    ssize_t nread = getline(&line, &cap, file);
    if (nread == -1)
      break; // EOF
    struct command_line *cls = parse_input(line);
    if (!cls)
      continue;

    // cls contain multiple pipelines (separated by ;)             (1)
    // each pipeline contains multiple command (separated by |)    (2)
    // (1) cls: "ls | wc -l ; pwd"
    // (2) cls.pipelines: ["ls | wc -l", "pwd"]
    // (3) commands: [["ls", "wc -l"], ["pwd"]]
    // (4) argv: ["ls", "wc -l"]
    for (int i = 0; i < cls->num_pipelines; i++)
    {
      struct pipeline *p = &cls->pipelines[i];
      char **command = p->commands[0].argv;

      if (p->num_commands == 1) // single command in a pipeline
      {
        int b = shell_self_builtin(command, false);
        if (b >= 0)
        {
          last_status = b;
          continue;
        }

        pid_t pid = fork();
        if (pid < 0) // fork failed
        {
          perror("fork");
          exit(1);
        }

        if (pid == 0) // child
        {
          char *program = resolve_path(command[0]);

          if (!program)
          {
            fprintf(stderr, "%s: Command not found\n", command[0]);
            _exit(1);
          }
          execv(program, command);

          // execv failed
          free(program);
          fprintf(stderr, "%s: Command not found\n", command[0]);
          _exit(1);
        }
        else // parent
        {
          int st = 0;
          if (waitpid(pid, &st, 0) < 0) // 0 refers to blocking wait
          {
            perror("waitpid");
            exit(1);
          }
          if (WIFEXITED(st))
            last_status = WEXITSTATUS(st);
          else
            last_status = 1;
        }
      }
      else
      {

        int commands_number = p->num_commands;
        int pipes[127][2]; // 2 refers to read end and write end of the pipe

        for (int i = 0; i < commands_number - 1; i++) // n commands, n-1 pipes
        {
          if (pipe(pipes[i]) < 0)
          {
            perror("pipe");
            exit(1);
          }
        }

        pid_t last_pid = -1;
        for (int i = 0; i < commands_number; i++)
        {
          pid_t pid = fork();
          if (pid < 0)
          {
            perror("fork");
            exit(1);
          }

          if (pid == 0)
          {
            // pipeline read
            if (i > 0) // only the first command reads from stdin
            {
              if (dup2(pipes[i - 1][0], STDIN_FILENO) < 0)
              {
                perror("dup2");
                _exit(1);
              }
            }

            // pipeline write
            if (i < commands_number - 1) // only the last command writes to stdout
            {
              if (dup2(pipes[i][1], STDOUT_FILENO) < 0)
              {
                perror("dup2");
                _exit(1);
              }
            }

            for (int j = 0; j < commands_number - 1; j++)
            {
              close(pipes[j][0]);
              close(pipes[j][1]);
            }

            char **command = p->commands[i].argv;
            int b = shell_self_builtin(command, true);
            if (b != -1)
            {
              //  fflush(NULL); // we don't use that cause it will flush all the streams
              fflush(stdout); // force the output to be flushed
              _exit(b);
            }

            char *program = resolve_path(command[0]);
            if (!program)
            {
              fprintf(stderr, "%s: Command not found\n", command[0]);
              _exit(1);
            }

            execv(program, command);

            free(program);
            fprintf(stderr, "%s: Command not found\n", command[0]);
            _exit(1);
          }
          if (i == commands_number - 1)
            last_pid = pid;
        }

        for (int i = 0; i < commands_number - 1; i++)
        {
          close(pipes[i][0]);
          close(pipes[i][1]);
        }

        // cause the waitpid will wait for all the children to exit,
        // the order of the children is not guaranteed,
        // we need to get the status of the last command
        // test 37: Fail first and then success
        int status = 0;
        for (int i = 0; i < commands_number; i++)
        {
          int st = 0;
          pid_t w = wait(&st);

          if (w < 0)
          {
            perror("wait");
            exit(1);
          }
          if (w == last_pid)
            status = st; // we just need to get the status of the last command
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