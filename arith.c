#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#define CODE_BITS      32
#define TOP            ((1ULL << CODE_BITS) - 1)
#define HALF           (1ULL << (CODE_BITS - 1))
#define QUARTER        (1ULL << (CODE_BITS - 2))
#define THREE_QUARTERS (HALF + QUARTER)

#define MAX_FILE_SIZE  (1ULL << 30) 


static int compress_file(const char *in_path, const char *out_path)
{
    (void)in_path;
    (void)out_path;
    return 1;
}

static int decompress_file(const char *in_path, const char *out_path)
{
    (void)in_path;
    (void)out_path;
    return 1;
}

int main(int argc, char *argv[])
{
    if (argc < 4) {
        printf("  %s compress file.txt file.bin\n", argv[0]);
        printf("  %s decompress file.bin file1.txt\n", argv[0]);
        return 1;
    }
    if (strcmp(argv[1], "compress") == 0)
        return compress_file(argv[2], argv[3]);
    if (strcmp(argv[1], "decompress") == 0)
        return decompress_file(argv[2], argv[3]);

    printf("compress or decompress\n");
    return 1;
}