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
    uint64_t cum[257];
} Model;

static void build_cumulative(Model *m)
{
    m->cum[0] = 0;
    for (int b = 0; b < 256; b++)
        m->cum[b + 1] = m->cum[b] + m->freq[b];
}

typedef struct {
    FILE    *file;
    unsigned buffer;     // накопленные биты
    int      bits;       // сколько бит накоплено
} BitWriter;

static void put_bit(BitWriter *w, int bit)
{
    w->buffer = (w->buffer << 1) | (unsigned)bit;
    if (++w->bits == 8) {
        fputc((int)w->buffer, w->file);
        w->buffer = 0;
        w->bits = 0;
    }
}

static void put_bit_and_pending(BitWriter *w, int bit, uint64_t *pending)
{
    put_bit(w, bit);
    for (; *pending > 0; (*pending)--)
        put_bit(w, !bit);
}


static void encode(const uint8_t *data, size_t size, const Model *m, BitWriter *w)
{
    uint64_t low = 0, high = TOP, pending = 0;
    uint64_t total = m->cum[256];

    for (size_t i = 0; i < size; i++) {
        uint64_t range = high - low + 1;
        high = low + range * m->cum[data[i] + 1] / total - 1;
        low  = low + range * m->cum[data[i]]     / total;

        for (;;) {
            if (high < HALF) {
                put_bit_and_pending(w, 0, &pending);
            } else if (low >= HALF) {
                put_bit_and_pending(w, 1, &pending);
                low -= HALF;
                high -= HALF;
            } else if (low >= QUARTER && high < THREE_QUARTERS) {
                pending++;
                low -= QUARTER;
                high -= QUARTER;
            } else {
                break;
            }
            low <<= 1;
            high = (high << 1) | 1;
        }
    }

    pending++;
    put_bit_and_pending(w, low >= QUARTER, &pending);

    while (w->bits != 0)
        put_bit(w, 0);
}


typedef struct {
    const uint8_t *data;
    size_t         size;
    size_t         pos;      // номер бита от начала потока
} BitReader;

static int get_bit(BitReader *r)
{
    size_t byte = r->pos / 8;
    if (byte >= r->size)
        return 0;
    int bit = (r->data[byte] >> (7 - r->pos % 8)) & 1;
    r->pos++;
    return bit;
}

static void decode(const Model *m, BitReader *r, uint8_t *out, size_t size)
{
    uint64_t low = 0, high = TOP, value = 0;
    uint64_t total = m->cum[256];

    for (int i = 0; i < CODE_BITS; i++)
        value = (value << 1) | (uint64_t)get_bit(r);

    for (size_t i = 0; i < size; i++) {
        uint64_t range = high - low + 1;
        uint64_t scaled = ((value - low + 1) * total - 1) / range;

        int b = 0;
        while (b < 255 && m->cum[b + 1] <= scaled)
            b++;
        out[i] = (uint8_t)b;

        high = low + range * m->cum[b + 1] / total - 1;
        low  = low + range * m->cum[b]     / total;

        for (;;) {
            if (high < HALF) {
            } else if (low >= HALF) {
                low -= HALF;
                high -= HALF;
                value -= HALF;
            } else if (low >= QUARTER && high < THREE_QUARTERS) {
                low -= QUARTER;
                high -= QUARTER;
                value -= QUARTER;
            } else {
                break;
            }
            low <<= 1;
            high = (high << 1) | 1;
            value = (value << 1) | (uint64_t)get_bit(r);
        }
    }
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

static uint64_t read_le(const uint8_t *p, int bytes)
{
    uint64_t value = 0;
    for (int i = 0; i < bytes; i++)
        value |= (uint64_t)p[i] << (8 * i);
    return value;
}

static double elapsed(clock_t start)
{
    return (double)(clock() - start) / CLOCKS_PER_SEC;
}

static int compress_file(const char *in_path, const char *out_path)
{
    clock_t start = clock();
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
    if (size == 0) {                       // пустой файл -> пустой файл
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
    
    BitWriter writer = { out, 0, 0 };
    encode(data, size, &model, &writer);
    
    long compressed = ftell(out);
    fclose(out);
    free(data);

    printf("Исходный размер: %zu байт\n", size);
    printf("Сжатый размер: %ld байт\n", compressed);
    printf("Степень сжатия: %.1f%%\n", ((double)size - compressed) / size * 100.0);
    printf("Затраченное время: %.3f с\n", elapsed(start));
    return 0;
}


static int decompress_file(const char *in_path, const char *out_path)
{
    clock_t start = clock();

    size_t file_size = 0;
    uint8_t *file = read_file(in_path, &file_size);
    if (!file) {
        printf("Ошибка чтения\n");
        return 1;
    }

    size_t out_size = 0;
    uint8_t *result = NULL;

    if (file_size > 0) {
        if (file_size < 6) {
            printf("Ошибка: повреждённый файл\n");
            free(file);
            return 1;
        }
        size_t symbols = (size_t)read_le(file, 2);
        out_size = (size_t)read_le(file + 2, 4);
        size_t header = 6 + symbols * 5;
        if (symbols < 1 || symbols > 256 || file_size < header) {
            printf("Ошибка: повреждённая таблица частот\n");
            free(file);
            return 1;
        }

        Model model = {0};
        for (size_t i = 0; i < symbols; i++) {
            const uint8_t *entry = file + 6 + i * 5;
            model.freq[entry[0]] = (uint32_t)read_le(entry + 1, 4);
        }
        build_cumulative(&model);
        if (model.cum[256] == 0) {
            printf("Ошибка: нулевая сумма частот\n");
            free(file);
            return 1;
        }

        result = malloc(out_size > 0 ? out_size : 1);
        if (!result) {
            printf("Ошибка: не хватает памяти\n");
            free(file);
            return 1;
        }
        BitReader reader = { file + header, file_size - header, 0 };
        decode(&model, &reader, result, out_size);
    }

    FILE *out = fopen(out_path, "wb");
    if (!out) {
        printf("Ошибка записи\n");
        free(result);
        free(file);
        return 1;
    }
    if (out_size > 0)
        fwrite(result, 1, out_size, out);
    fclose(out);

    printf("Распаковано: %zu байт\n", out_size);
    printf("Затраченное время: %.3f с\n", elapsed(start));
    free(result);
    free(file);
    return 0;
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