//
// Created by stefan on 4/8/26.
//

#ifndef CLOX_TABLE_H
#define CLOX_TABLE_H

#include "common.h"
#include "value.h"

#define TABLE_MAX_LOAD 0.75

typedef struct {
    ObjString* key;
    Value value;
} Entry;

typedef struct {
    int count;
    int capacity;
    Entry* entries;
} Table;

void initTable(Table* table);
void freeTable(Table* table);
bool tableSet(Table* table, ObjString* key, Value value);
bool tableGet(Table* table, ObjString const* key, Value* value);
bool tableDelete(Table* table, ObjString const* key);
void tableAddAll(Table* from, Table* to);
ObjString* tableFindString(Table* table, char const* chars, int length, uint32_t hash);
void tableRemoveWhite(Table* table);

#endif //CLOX_TABLE_H
