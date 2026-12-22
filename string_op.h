#pragma once

#include <stdlib.h>
#include <string.h>
#include <stddef.h>

typedef struct {
    const char* data;
    size_t len;
} string_view;


bool string_equal(string_view* l, string_view* r) {
    return l->len == r->len && memcmp(l->data, r->data, l->len) == 0;
}

#define STRING_VIEW_FROM_LITERAL(str) \
    ((string_view){ .data = (str), .len = sizeof(str) - 1 })


string_view string_from_cstr(const char* str) {
    string_view s;
    s.len = strlen(str);
    s.data = str;
    return s;
}

typedef struct {
    string_view* splits;
    size_t count;
    size_t capacity;
} string_splits;

static string_splits split_string(const char* str, size_t len, const char* split_by) {
    string_splits result;
    const char* data = str;
    size_t result_i = 0;
    size_t split_by_len = strlen(split_by);

    result.capacity = 8;
    result.splits = (string_view*)calloc(result.capacity, sizeof(string_view)); // fixed: (count, size)
    result.count = 0;
    if (!result.splits) {                                                       // added: NULL check
        perror("calloc()");
        abort();
    }

    for (size_t i = 0; i < len; ++i) {
        if (i + split_by_len <= len && memcmp(&str[i], split_by, split_by_len) == 0) { // fixed: <=
            result.splits[result_i].data = data;                              // fixed: .data, not .data
            result.splits[result_i].len = &str[i] - data;
            result.count += 1;
            result_i += 1;
            data = &str[i + split_by_len];
            i += split_by_len - 1;                                              // fixed: loop's ++i adds the last 1

            if (result.count == result.capacity) {
                result.capacity *= 2;
                string_view* temp = (string_view*)realloc(result.splits, sizeof(string_view) * result.capacity);
                if (temp) {
                    result.splits = temp;
                } else {
                    perror("realloc()");
                    abort();
                }
            }
        }
    }

    // added: the piece after the last delimiter (always has room, since we grow right after each append)
    result.splits[result_i].data = data;
    result.splits[result_i].len = &str[len] - data;
    result.count += 1;

    return result;
}

static void free_splits(string_splits* splits) {
    if (splits) {
        free(splits->splits);
        splits->splits = NULL;
    }
}

