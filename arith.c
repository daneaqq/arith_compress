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

typedef struct {
    uint32_t freq[256];
    uint64_t cum[257];   /* cum[b] = сумма частот всех байтов меньше b; cum[256] = total */
} Model;

static void build_cumulative(Model *m)
{
    m->cum[0] = 0;
    for (int b = 0; b < 256; b++)
        m->cum[b + 1] = m->cum[b] + m->freq[b];
}

static uint8_t *read_file(const char *path, size_t *size)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    rewind(f);
    uint8_t *buf = malloc(len > 0 ? (size_t)len : 1);
    if (buf)
        *size = fread(buf, 1, (size_t)len, f);
    fclose(f);
    return buf;
}

static void write_le(FILE *f, uint64_t value, int bytes)
{
    for (int i = 0; i < bytes; i++)
        fputc((int)((value >> (8 * i)) & 0xFF), f);
}

static int compress_file(const char *in_path, const char *out_path)
{
    size_t size = 0;
    uint8_t *data = read_file(in_path, &size);
    if (!data) {
        printf("Ошибка чтения\n");
        return 1;
    }
    if (size > MAX_FILE_SIZE) {
        printf("Файл слишком большой (максимум 1 ГБ)\n");
        free(data);
        return 1;
    }

    FILE *out = fopen(out_path, "wb");
    if (!out) {
        printf("Ошибка записи\n");
        free(data);
        return 1;
    }
    if (size == 0) {                       /* пустой файл -> пустой файл */
        fclose(out);
        free(data);
        printf("Файл пуст\n");
        return 0;
    }

    Model model = {0};
    for (size_t i = 0; i < size; i++)
        model.freq[data[i]]++;
    build_cumulative(&model);

    int symbols = 0;
    for (int b = 0; b < 256; b++)
        symbols += model.freq[b] > 0;

    write_le(out, (uint64_t)symbols, 2);
    write_le(out, size, 4);
    for (int b = 0; b < 256; b++) {
        if (model.freq[b] > 0) {
            fputc(b, out);
            write_le(out, model.freq[b], 4);
        }
    }

    fclose(out);
    free(data);
    return 0;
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