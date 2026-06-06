//
// Created by stefan on 3/28/26.
//

#ifndef CLOX_COMPILER_H
#define CLOX_COMPILER_H

#include "chunk.h"
#include "object.h"

ObjFunction* compile(char const* source);
void markCompilerRoots();

#endif //CLOX_COMPILER_H
