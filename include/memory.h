//
// Created by stefan on 3/20/26.
//

#ifndef CLOX_MEMORY_H
#define CLOX_MEMORY_H

#include "common.h"
#include "object.h"
#include "table.h"

#define GC_HEAP_GROW_FACTOR 2

#define ALLOCATE(type, count) \
    (type*)(reallocate(nullptr, 0, sizeof(type) * (count)))

#define FREE(type, pointer) \
    reallocate(pointer, sizeof(type), 0)

#define ALLOCATE_OBJ(type, tag) \
    (type*)(allocateObject(sizeof(type), tag))

#define GROW_CAPACITY(capacity) \
    ((capacity < 8 ? 8 : (capacity) * 2))

#define GROW_ARRAY(type, pointer, oldSize, newSize) \
    (type*)reallocate(pointer, sizeof(type) * (oldSize), sizeof(type) * (newSize))

#define FREE_ARRAY(type, pointer, oldSize) \
    reallocate(pointer, sizeof(type) * (oldSize), 0)

void* reallocate(void* pointer, size_t oldSize, size_t newSize);
void collectGarbage();
void markValue(Value value);
void markObject(Obj* object);
void markTable(Table* table);
void freeObjects();
#endif //CLOX_MEMORY_H
