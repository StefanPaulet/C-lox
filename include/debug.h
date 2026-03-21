//
// Created by stefan on 3/20/26.
//

#ifndef CLOX_DEBUG_H
#define CLOX_DEBUG_H

#include "chunk.h"

void disassembleChunk(Chunk const* chunk, char const* name);
int disassembleInstruction(Chunk const* chunk, int offset);

#endif //CLOX_DEBUG_H
