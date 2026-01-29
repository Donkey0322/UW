#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

typedef struct
{
    char *original;
    char **words;
    int word_count;
} Sentence;

static int global_k = 0;

Sentence parse(char *line)
{
    Sentence instance;
    instance.original = line;
    instance.words = NULL;
    instance.word_count = 0;

    int space_count = 0;
    for (int i = 0; line[i] != '\0'; i++)
    {
        if (line[i] == ' ')
        {
            space_count++;
        }
    }
    instance.word_count = space_count + 1;
    instance.words = (char **)malloc(instance.word_count * sizeof(char *));

    char *line_copy = strdup(line);
    char *token = strtok(line_copy, " ");
    int index = 0;
    while (token != NULL && index < instance.word_count)
    {
        instance.words[index] = strdup(token);
        index++;
        token = strtok(NULL, " ");
    }
    free(line_copy);

    return instance;
}

char *kth_word(Sentence *instance)
{
    int index = (global_k > 0) ? global_k - 1 : instance->word_count + global_k;
    if (index < 0 || index >= instance->word_count)
    {
        return NULL;
    }
    return instance->words[index];
}

int min(int a, int b)
{
    return a < b ? a : b;
}

int compare_sentences(const void *a, const void *b)
{
    Sentence *sentence_a = (Sentence *)a;
    Sentence *sentence_b = (Sentence *)b;

    char *a_kth_word = kth_word(sentence_a);
    char *b_kth_word = kth_word(sentence_b);

    int cmp = strcmp(a_kth_word, b_kth_word);
    if (cmp != 0)
    {
        return cmp;
    }

    int min_words = min(sentence_a->word_count, sentence_b->word_count);
    for (int i = 0; i < min_words; i++)
    {
        cmp = strcmp(sentence_a->words[i], sentence_b->words[i]);
        if (cmp != 0)
        {
            return cmp;
        }
    }
    return sentence_a->word_count - sentence_b->word_count;
}

int main(int argc, char *argv[])
{
    if (argc < 3 || argc > 4)
    {
        return 1;
    }

    int u_mode = 0;
    int arg_index = 1;
    if (strcmp(argv[arg_index], "-u") == 0)
    {
        u_mode = 1;
        arg_index++;
    }
    if (argc - arg_index != 2) // means there aren't 2 more arguments after the -u option
    {
        return 1;
    }

    // deal with filename
    char *filename = argv[arg_index];
    FILE *target_file = fopen(filename, "r");
    if (!target_file)
    {
        return 1;
    }

    // deal with k
    char *end_pointer;
    int k = (int)strtol(argv[arg_index + 1], &end_pointer, 10);
    if (*end_pointer != '\0' || k == 0)
    {
        return 1;
    }
    global_k = k;

    // deal with sentences
    Sentence *sentences = NULL; // array of sentences
    int sentence_count = 0;
    int capacity = 100;
    sentences = (Sentence *)malloc(capacity * sizeof(Sentence));

    char *line = NULL;
    size_t len = 0;
    ssize_t read;
    while ((read = getline(&line, &len, target_file)) != -1)
    {
        if (read > 0 && line[read - 1] == '\n')
        {
            line[read - 1] = '\0';
        }
        // if the capacity is not enough, realloc
        if (sentence_count >= capacity)
        {
            capacity *= 2;
            Sentence *new_sentences = realloc(sentences, capacity * sizeof(Sentence));
            sentences = new_sentences;
        }

        // parse the sentence
        Sentence instance = parse(line);
        if (instance.word_count >= abs(k))
        {
            sentences[sentence_count].original = strdup(line);
            sentences[sentence_count].words = instance.words;
            sentences[sentence_count].word_count = instance.word_count;
            sentence_count++;
        }
        else
        {
            for (int i = 0; i < instance.word_count; i++)
            {
                free(instance.words[i]);
            }
            free(instance.words);
        }
    }
    free(line);
    fclose(target_file);

    qsort(sentences, sentence_count, sizeof(Sentence), compare_sentences);
    for (int i = 0; i < sentence_count; i++)
    {
        if (u_mode)
        {
            if (i > 0)
            {
                if (strcmp(sentences[i].original, sentences[i - 1].original) == 0)
                {
                    continue;
                }
            }
        }

        printf("%s", sentences[i].words[0]);
        for (int j = 1; j < sentences[i].word_count; j++)
        {
            printf(" ");
            printf("%s", sentences[i].words[j]);
        }
        printf("\n");
    }

    for (int i = 0; i < sentence_count; i++)
    {
        free(sentences[i].original);
        for (int j = 0; j < sentences[i].word_count; j++)
        {
            free(sentences[i].words[j]);
        }
        free(sentences[i].words);
    }
    free(sentences);
    return 0;
}
