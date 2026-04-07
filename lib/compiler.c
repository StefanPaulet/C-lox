//
// Created by stefan on 3/28/26.
//

#include "compiler.h"
#ifdef DEBUG_PRINT_CODE
#include "debug.h"
#endif
#include "scanner.h"
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    Token current;
    Token previous;
    bool hadError;
    bool panicMode;
} Parser;

typedef enum {
    PREC_NONE,
    PREC_ASSIGNMENT,  // =
    PREC_TERNARY,     // ?:
    PREC_OR,          // or
    PREC_AND,         // and
    PREC_EQUALITY,    // == !=
    PREC_COMPARISON,  // < > <= >=
    PREC_TERM,        // + -
    PREC_FACTOR,      // * /
    PREC_UNARY,       // ! -
    PREC_CALL,        // . ()
    PREC_PRIMARY
} Precedence;

typedef void (*ParseFn)();
typedef struct {
    ParseFn prefix;
    ParseFn infix;
    Precedence precedence;
} ParseRule;

Parser parser;
Chunk* compilingChunk;


static void errorAt(Token const* at, char const* message) {
    if (parser.panicMode) return;
    parser.panicMode = true;

    fprintf(stderr, "[line %d] Error", at->line);

    if (at->type == TOKEN_EOF) {
        fprintf(stderr, " at end");
    } else if (at->type == TOKEN_ERROR) {
        //empty on purpose;
    } else {
        fprintf(stderr, " at '%.*s'", at->length, at->start);
    }
    fprintf(stderr, ": %s\n", message);
    parser.hadError = true;
}
static void errorAtCurrent(char const* message) {
    errorAt(&parser.current, message);
}
static void error(char const* message) {
    errorAt(&parser.previous, message);
}


static void advance() {
    parser.previous = parser.current;
    while(true) {
        parser.current = scanToken();
        if (parser.current.type != TOKEN_ERROR) break;

        errorAtCurrent(parser.current.start);
    }
}
static void consume(TokenType type, char const* message) {
    if (parser.current.type == type) {
        advance();
        return;
    }
    errorAtCurrent(message);
}


static Chunk* currentChunk() {
    return compilingChunk;
}

static void emitByte(uint8_t byte) {
    writeChunk(currentChunk(), byte, parser.previous.line);
}
static void emitBytes(uint8_t byte1, uint8_t byte2) {
    emitByte(byte1);
    emitByte(byte2);
}
static void emitReturn() { emitByte(OP_RETURN); }
static void emitConstant(Value value) {
    int constant = addConstant(currentChunk(), value);

    if (constant < 256) {
        emitBytes(OP_CONSTANT, (uint8_t)constant);
        return;
    }
    emitBytes(OP_LONG_CONSTANT, (uint8_t)(constant & 0xFF));
    emitBytes((uint8_t)(constant >> 8 & 0xFF), (uint8_t)(constant >> 16 & 0xFF));
}
static void endCompiler() {
    emitReturn();
#ifdef DEBUG_PRINT_CODE
    if (!parser.hadError) {
        disassembleChunk(currentChunk(), "code");
    }
#endif
}

static void expression();
static ParseRule* getRule(TokenType type);

static void parsePrecedence(Precedence precedence) {
    advance();
    ParseFn prefixRule = getRule(parser.previous.type)->prefix;
    if (prefixRule == nullptr) {
        error("Expect expression.");
        return;
    }
    prefixRule();

    while (precedence <= getRule(parser.current.type)->precedence) {
        advance();
        ParseFn infixRule = getRule(parser.previous.type)->infix;
        infixRule();
    }
}

static void expression() {
    parsePrecedence(PREC_ASSIGNMENT);
}

static void ternary() {
    parsePrecedence(PREC_ASSIGNMENT);
    consume(TOKEN_COLON, "Expect ':' after the true branch of conditional operator");
    parsePrecedence(PREC_ASSIGNMENT);

    emitByte(OP_TERNARY);
}

static void binary() {
    TokenType operatorType = parser.previous.type;
    ParseRule const* rule = getRule(operatorType);
    parsePrecedence((Precedence)(rule->precedence + 1));

    switch (operatorType) {
        case TOKEN_PLUS: { emitByte(OP_ADD); break; }
        case TOKEN_MINUS: { emitByte(OP_SUBTRACT); break; }
        case TOKEN_STAR: { emitByte(OP_MULTIPLY); break; }
        case TOKEN_SLASH: { emitByte(OP_DIVIDE); break; }
        case TOKEN_BANG_EQUAL: { emitBytes(OP_EQUAL, OP_NOT); break; }
        case TOKEN_EQUAL_EQUAL: { emitByte(OP_EQUAL); break; }
        case TOKEN_GREATER: { emitByte(OP_GREATER); break; }
        case TOKEN_GREATER_EQUAL: { emitBytes(OP_LESS, OP_NOT); break; }
        case TOKEN_LESS: { emitByte(OP_LESS); break; }
        case TOKEN_LESS_EQUAL: { emitBytes(OP_GREATER, OP_NOT); break; }
        default: return;
    }
}

static void unary() {
    TokenType operatorType = parser.previous.type;

    parsePrecedence(PREC_UNARY);

    switch (operatorType) {
        case TOKEN_MINUS: { emitByte(OP_NEGATE); break; }
        case TOKEN_BANG: { emitByte(OP_NOT); break; }
        default: return;
    }
}

static void number() {
    double value = strtod(parser.previous.start, nullptr);
    emitConstant(NUMBER_VAL(value));
}

static void string() {
    emitConstant(OBJ_VAL(makeConstString(parser.previous.start + 1, parser.previous.length - 2)));
}

static void literal() {
    switch (parser.previous.type) {
        case TOKEN_NIL: emitByte(OP_NIL); break;
        case TOKEN_TRUE: emitByte(OP_TRUE); break;
        case TOKEN_FALSE: emitByte(OP_FALSE); break;
        default: return;
    }
}

static void grouping() {
    expression();
    consume(TOKEN_RIGHT_PAREN, "Expect ')' after expression");
}

ParseRule rules[] = {
        [TOKEN_LEFT_PAREN]    = {grouping,    nullptr,   PREC_NONE},
        [TOKEN_RIGHT_PAREN]   = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_LEFT_BRACE]    = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_RIGHT_BRACE]   = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_COMMA]         = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_DOT]           = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_MINUS]         = {unary,       binary,    PREC_TERM},
        [TOKEN_PLUS]          = {nullptr,     binary,    PREC_TERM},
        [TOKEN_SEMICOLON]     = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_SLASH]         = {nullptr,     binary,    PREC_FACTOR},
        [TOKEN_STAR]          = {nullptr,     binary,    PREC_FACTOR},
        [TOKEN_BANG]          = {unary,       nullptr,   PREC_NONE},
        [TOKEN_BANG_EQUAL]    = {nullptr,     binary,    PREC_EQUALITY},
        [TOKEN_EQUAL]         = {nullptr,     nullptr,   PREC_ASSIGNMENT},
        [TOKEN_EQUAL_EQUAL]   = {nullptr,     binary,    PREC_EQUALITY},
        [TOKEN_GREATER]       = {nullptr,     binary,    PREC_COMPARISON},
        [TOKEN_GREATER_EQUAL] = {nullptr,     binary,    PREC_COMPARISON},
        [TOKEN_LESS]          = {nullptr,     binary,    PREC_COMPARISON},
        [TOKEN_LESS_EQUAL]    = {nullptr,     binary,    PREC_COMPARISON},
        [TOKEN_COLON]         = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_QUESTION]      = {nullptr,     ternary,   PREC_TERNARY},
        [TOKEN_IDENTIFIER]    = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_STRING]        = {string,      nullptr,   PREC_NONE},
        [TOKEN_NUMBER]        = {number,      nullptr,   PREC_NONE},
        [TOKEN_AND]           = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_CLASS]         = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_ELSE]          = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_FALSE]         = {literal,     nullptr,   PREC_NONE},
        [TOKEN_FOR]           = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_FUN]           = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_IF]            = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_NIL]           = {literal,     nullptr,   PREC_NONE},
        [TOKEN_OR]            = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_PRINT]         = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_RETURN]        = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_SUPER]         = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_THIS]          = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_TRUE]          = {literal,     nullptr,   PREC_NONE},
        [TOKEN_VAR]           = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_WHILE]         = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_ERROR]         = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_EOF]           = {nullptr,     nullptr,   PREC_NONE},
};
static ParseRule* getRule(TokenType type) { return &rules[type]; }


bool compile(char const* source, Chunk* chunk) {
    initScanner(source);
    parser.hadError = false;
    parser.panicMode = false;
    compilingChunk = chunk;

    advance();
    expression();
    consume(TOKEN_EOF, "Expect end of expression.");

    endCompiler();
    return !parser.hadError;
}