//
// Created by stefan on 3/20/26.
//

#ifndef CLOX_CHUNK_H
#define CLOX_CHUNK_H

#include "common.h"
#include "value.h"

typedef enum {
    OP_CONSTANT,
    OP_NIL,
    OP_TRUE,
    OP_FALSE,
    OP_POP,
    OP_GET_LOCAL,
    OP_GET_LOCAL_LONG,
    OP_SET_LOCAL,
    OP_SET_LOCAL_LONG,
    OP_GET_UPVALUE,
    OP_SET_UPVALUE,
    OP_GET_GLOBAL,
    OP_GET_GLOBAL_LONG,
    OP_SET_GLOBAL,
    OP_SET_GLOBAL_LONG,
    OP_DEFINE_GLOBAL,
    OP_DEFINE_GLOBAL_LONG,
    OP_EQUAL,
    OP_GREATER,
    OP_LESS,
    OP_LONG_CONSTANT,
    OP_NEGATE,
    OP_ADD,
    OP_SUBTRACT,
    OP_MULTIPLY,
    OP_DIVIDE,
    OP_NOT,
    OP_TERNARY,
    OP_PRINT,
    OP_DUP,
    OP_JUMP,
    OP_JUMP_IF_FALSE,
    OP_LOOP,
    OP_CALL,
    OP_INVOKE,
    OP_INVOKE_LONG,
    OP_SUPER_INVOKE,
    OP_SUPER_INVOKE_LONG,
    OP_CLOSURE,
    OP_CLOSURE_LONG,
    OP_CLOSE_UPVALUE,
    OP_RETURN,
    OP_CLASS,
    OP_CLASS_LONG,
    OP_INHERIT,
    OP_GET_SUPER,
    OP_GET_SUPER_LONG,
    OP_GET_PROPERTY,
    OP_GET_PROPERTY_LONG,
    OP_SET_PROPERTY,
    OP_SET_PROPERTY_LONG,
    OP_METHOD,
    OP_METHOD_LONG,
} OpCode;

typedef struct {
    int line;
    int offset;
} LineInfo;

typedef struct {
    int size;
    int capacity;
    LineInfo* lines;
} ChunkLine;

typedef struct {
    int size;
    int capacity;
    uint8_t* code;
    ValueArray constants;
    ChunkLine lineInfo;
} Chunk;

void initChunkLine(ChunkLine* chunkLine);
void writeChunkLine(ChunkLine* chunkLine, int line, int instructionIdx);
void freeChunkLine(ChunkLine* chunkLine);

void initChunk(Chunk* chunk);
void writeChunk(Chunk* chunk, uint8_t byte, int line);
void freeChunk(Chunk* chunk);
int addConstant(Chunk* chunk, Value value);
int getLine(Chunk const* chunk, int instructionIdx);

#endif //CLOX_CHUNK_H
