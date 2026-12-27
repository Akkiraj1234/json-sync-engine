/*
 * V1 trie vs. yyjson mutable document: speed and heap memory.
 *
 * Memory is counted by wrapping malloc/calloc/realloc/free at link time
 * (see the Makefile), so it covers V1 and yyjson.c alike. Each block costs
 * malloc_usable_size() plus one size_t for glibc's chunk header.
 * Timing and memory run in separate passes, so counting is off while timing.
 */
#define _POSIX_C_SOURCE 200809L

#include <yyjson.h>

#include "v1_adapter.h"

#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define REPEATS 5
#define PATH_LEN 48

/* ---------- allocation tracking ---------- */

void *__real_malloc(size_t);
void *__real_calloc(size_t, size_t);
void *__real_realloc(void *, size_t);
void __real_free(void *);

static int tracking;
static size_t live_bytes, peak_bytes, alloc_calls;

static size_t block_size(void *p)
{
    return malloc_usable_size(p) + sizeof(size_t);
}

static void count_add(void *p)
{
    if (!tracking || !p)
        return;

    alloc_calls++;
    live_bytes += block_size(p);

    if (live_bytes > peak_bytes)
        peak_bytes = live_bytes;
}

static void count_remove(size_t size)
{
    if (tracking)
        live_bytes -= size;
}

void *__wrap_malloc(size_t size)
{
    void *p = __real_malloc(size);
    count_add(p);
    return p;
}

void *__wrap_calloc(size_t n, size_t size)
{
    void *p = __real_calloc(n, size);
    count_add(p);
    return p;
}

void *__wrap_realloc(void *old, size_t size)
{
    size_t old_size = old ? block_size(old) : 0;
    void *p = __real_realloc(old, size);

    if (p)
    {
        count_remove(old_size);
        count_add(p);
    }

    return p;
}

void __wrap_free(void *p)
{
    if (p)
        count_remove(block_size(p));

    __real_free(p);
}

/* ---------- helpers ---------- */

enum { LOAD, UPDATE, ADD, DELETE, READ, SYNC, PHASES };

static const char *phase_name[PHASES] = {
    "load", "update", "add", "delete", "read", "sync"
};

typedef struct
{
    double ms[PHASES];
    size_t loaded, final, peak, allocs, leaked, sync_bytes;
} Results;

typedef struct
{
    size_t count;
    char *json;
    char (*key)[PATH_LEN];    /* item_N        */
    char (*name)[PATH_LEN];   /* item_N.name   */
    char (*extra)[PATH_LEN];  /* item_N.extra  */
    char (*active)[PATH_LEN]; /* item_N.active */
} Dataset;

static void die(const char *message)
{
    fprintf(stderr, "benchmark: %s\n", message);
    exit(EXIT_FAILURE);
}

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);

    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1000000.0;
}

/* Time since *mark, then restart the mark. */
static double lap(double *mark)
{
    double now = now_ms();
    double elapsed = now - *mark;

    *mark = now;

    return elapsed;
}

static Dataset make_dataset(size_t count)
{
    Dataset d = { .count = count };
    yyjson_mut_doc *doc = yyjson_mut_doc_new(NULL);
    yyjson_mut_val *root = yyjson_mut_obj(doc);

    d.key = malloc(count * PATH_LEN);
    d.name = malloc(count * PATH_LEN);
    d.extra = malloc(count * PATH_LEN);
    d.active = malloc(count * PATH_LEN);

    if (!doc || !root || !d.key || !d.name || !d.extra || !d.active)
        die("out of memory");

    yyjson_mut_doc_set_root(doc, root);

    for (size_t i = 0; i < count; i++)
    {
        snprintf(d.key[i], PATH_LEN, "item_%zu", i);
        snprintf(d.name[i], PATH_LEN, "item_%zu.name", i);
        snprintf(d.extra[i], PATH_LEN, "item_%zu.extra", i);
        snprintf(d.active[i], PATH_LEN, "item_%zu.active", i);

        yyjson_mut_val *item = yyjson_mut_obj(doc);
        yyjson_mut_val *address = yyjson_mut_obj(doc);

        yyjson_mut_obj_add_str(doc, item, "name", "Example user");
        yyjson_mut_obj_add_int(doc, item, "age", 20 + (int)(i % 40));
        yyjson_mut_obj_add_bool(doc, item, "active", 1);
        yyjson_mut_obj_add_str(doc, address, "city", "Jaipur");
        yyjson_mut_obj_add_str(doc, address, "country", "India");
        yyjson_mut_obj_add_val(doc, item, "address", address);
        yyjson_mut_obj_add(root, yyjson_mut_strcpy(doc, d.key[i]), item);
    }

    d.json = yyjson_mut_write(doc, 0, NULL);
    yyjson_mut_doc_free(doc);

    if (!d.json)
        die("dataset generation failed");

    return d;
}

static void free_dataset(Dataset *d)
{
    free(d->json);
    free(d->key);
    free(d->name);
    free(d->extra);
    free(d->active);
}

/* ---------- workloads ---------- */

static yyjson_mut_val *get_item(yyjson_mut_doc *doc, const char *key)
{
    yyjson_mut_val *item =
        yyjson_mut_obj_get(yyjson_mut_doc_get_root(doc), key);

    if (!item)
        die("yyjson item missing");

    return item;
}

static void run_yyjson(const Dataset *d, Results *r)
{
    double mark = now_ms();

    yyjson_doc *doc = yyjson_read(d->json, strlen(d->json), 0);
    yyjson_mut_doc *mut = yyjson_doc_mut_copy(doc, NULL);

    yyjson_doc_free(doc);

    if (!mut)
        die("yyjson load failed");

    r->ms[LOAD] = lap(&mark);
    r->loaded = live_bytes;

    for (size_t i = 0; i < d->count; i++)
    {
        yyjson_mut_val *item = get_item(mut, d->key[i]);

        yyjson_mut_obj_remove_str(item, "name");
        yyjson_mut_obj_add_str(mut, item, "name", "Updated user");
    }

    r->ms[UPDATE] = lap(&mark);

    for (size_t i = 0; i < d->count / 2; i++)
        yyjson_mut_obj_add_str(
            mut, get_item(mut, d->key[i]), "extra", "new value");

    r->ms[ADD] = lap(&mark);

    for (size_t i = 0; i < d->count / 3; i++)
        yyjson_mut_obj_remove_str(get_item(mut, d->key[i]), "active");

    r->ms[DELETE] = lap(&mark);

    size_t found = 0;

    for (size_t i = 0; i < d->count; i++)
        found += yyjson_mut_obj_get(
            get_item(mut, d->key[i]), "name") != NULL;

    r->ms[READ] = lap(&mark);

    /* Plain JSON has no change tracking: sync sends the whole document. */
    char *out = yyjson_mut_write(mut, 0, NULL);

    r->ms[SYNC] = lap(&mark);

    if (!out || found != d->count)
        die("yyjson workload failed");

    r->sync_bytes = strlen(out);
    r->final = live_bytes - (tracking ? block_size(out) : 0);

    free(out);
    yyjson_mut_doc_free(mut);
}

static void run_v1(const Dataset *d, Results *r)
{
    double mark = now_ms();

    V1Adapter *adapter = v1_adapter_create(d->json, "1");

    if (!adapter)
        die("V1 load failed");

    r->ms[LOAD] = lap(&mark);
    r->loaded = live_bytes;

    for (size_t i = 0; i < d->count; i++)
        v1_adapter_update(adapter, d->name[i], "\"Updated user\"", "2");

    r->ms[UPDATE] = lap(&mark);

    for (size_t i = 0; i < d->count / 2; i++)
        v1_adapter_add(adapter, d->extra[i], "\"new value\"", "3");

    r->ms[ADD] = lap(&mark);

    for (size_t i = 0; i < d->count / 3; i++)
        v1_adapter_delete(adapter, d->active[i], "4");

    r->ms[DELETE] = lap(&mark);

    size_t found = 0;

    for (size_t i = 0; i < d->count; i++)
        found += v1_adapter_get(adapter, d->name[i]) != NULL;

    r->ms[READ] = lap(&mark);

    char *out = v1_adapter_decode(adapter, "1");

    r->ms[SYNC] = lap(&mark);

    if (!out || found != d->count)
        die("V1 workload failed");

    r->sync_bytes = strlen(out);
    r->final = live_bytes - (tracking ? block_size(out) : 0);

    free(out);
    v1_adapter_destroy(adapter);
}

/* ---------- reporting ---------- */

static int compare_double(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;

    return (x > y) - (x < y);
}

static Results measure(void (*run)(const Dataset *, Results *),
                       const Dataset *d)
{
    Results timed[REPEATS] = {0};
    Results out = {0};

    for (int i = 0; i < REPEATS; i++)
        run(d, &timed[i]);

    live_bytes = peak_bytes = alloc_calls = 0;
    tracking = 1;
    run(d, &out);
    tracking = 0;

    out.peak = peak_bytes;
    out.allocs = alloc_calls;
    out.leaked = live_bytes;

    for (int p = 0; p < PHASES; p++)
    {
        double values[REPEATS];

        for (int i = 0; i < REPEATS; i++)
            values[i] = timed[i].ms[p];

        qsort(values, REPEATS, sizeof(*values), compare_double);
        out.ms[p] = values[REPEATS / 2];
    }

    return out;
}

static void report(FILE *csv, size_t count, const char *engine,
                   const Results *r)
{
    fprintf(csv, "%zu,%s", count, engine);

    for (int p = 0; p < PHASES; p++)
        fprintf(csv, ",%.4f", r->ms[p]);

    fprintf(csv, ",%zu,%zu,%zu,%zu,%zu,%zu\n",
            r->loaded, r->final, r->peak, r->allocs, r->leaked,
            r->sync_bytes);
}

static void row(const char *label, double yy, double v1)
{
    printf("  %-18s %14.3f %14.3f\n", label, yy, v1);
}

static void benchmark_size(FILE *csv, size_t count)
{
    Dataset d = make_dataset(count);
    Results yy = measure(run_yyjson, &d);
    Results v1 = measure(run_v1, &d);

    printf("\n%zu objects (%zu bytes of JSON)\n", count, strlen(d.json));
    printf("  %-18s %14s %14s\n", "time, ms", "yyjson", "V1");

    for (int p = 0; p < PHASES; p++)
        row(phase_name[p], yy.ms[p], v1.ms[p]);

    printf("  memory, KiB\n");
    row("after load", yy.loaded / 1024.0, v1.loaded / 1024.0);
    row("after workload", yy.final / 1024.0, v1.final / 1024.0);
    row("peak", yy.peak / 1024.0, v1.peak / 1024.0);
    row("leaked", yy.leaked / 1024.0, v1.leaked / 1024.0);
    printf("  %-18s %14zu %14zu\n", "allocations", yy.allocs, v1.allocs);
    printf("  %-18s %14zu %14zu\n", "sync bytes",
           yy.sync_bytes, v1.sync_bytes);

    report(csv, count, "yyjson", &yy);
    report(csv, count, "v1", &v1);
    free_dataset(&d);
}

int main(int argc, char **argv)
{
    /* Optional argument: skip sizes above this, e.g. ./benchmark 10000 */
    size_t limit = argc > 1 ? strtoull(argv[1], NULL, 10) : 10000;
    const size_t sizes[] = {100, 1000, 10000};
    FILE *csv = fopen("benchmark.csv", "w");

    if (!csv)
    {
        perror("benchmark.csv");
        return EXIT_FAILURE;
    }

    fprintf(csv, "objects,engine,load_ms,update_ms,add_ms,delete_ms,"
                 "read_ms,sync_ms,loaded_bytes,final_bytes,peak_bytes,"
                 "allocations,leaked_bytes,sync_bytes\n");

    /* yyjson key lookup is linear, so 100000 takes a while. */
    for (size_t i = 0; i < sizeof(sizes) / sizeof(*sizes); i++)
    {
        if (sizes[i] > limit)
            continue;

        benchmark_size(csv, sizes[i]);
        fflush(stdout);
    }

    fclose(csv);
    printf("\nResults saved to benchmark.csv\n");

    return 0;
}