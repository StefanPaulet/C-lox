//
// Created by stefan on 3/20/26.
//

#ifndef CLOX_MEMORY_H
#define CLOX_MEMORY_H

#include "common.h"

#define GROW_CAPACITY(capacity) \
    ((capacity < 8 ? 8 : (capacity) * 2))

#define GROW_ARRAY(type, pointer, oldSize, newSize) \
    (type*)reallocate(pointer, sizeof(type) * (oldSize), sizeof(type) * (newSize))

#define FREE_ARRAY(type, pointer, oldSize) \
    reallocate(pointer, sizeof(type) * (oldSize), 0)

void* reallocate(void* pointer, size_t oldSize, size_t newSize);
#endif //CLOX_MEMORY_H
