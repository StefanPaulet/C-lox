//
// Created by stefan on 3/28/26.
//

#include "compiler.h"
#ifdef DEBUG_PRINT_CODE
#include "debug.h"
#endif
#include "scanner.h"
#include "table.h"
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

typedef void (*ParseFn)(bool canAssign);
typedef struct {
    ParseFn prefix;
    ParseFn infix;
    Precedence precedence;
} ParseRule;

Parser parser;
Chunk* compilingChunk;
Table identifierStrings;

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

static bool check(TokenType type) {
    return parser.current.type == type;
}
static bool match(TokenType type) {
    if (!check(type)) return false;
    advance();
    return true;
}
static void synchronize() {
    parser.panicMode = false;

    while (parser.current.type != TOKEN_EOF) {
        if (parser.previous.type == TOKEN_SEMICOLON) return;
        switch (parser.current.type) {
            case TOKEN_CLASS:
            case TOKEN_FUN:
            case TOKEN_VAR:
            case TOKEN_FOR:
            case TOKEN_IF:
            case TOKEN_WHILE:
            case TOKEN_PRINT:
            case TOKEN_RETURN:
                return;
            default: break;
        }
        advance();
    }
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
static void emitConstantOps(OpCode shortCode, OpCode longCode, uint32_t constant) {
    if (constant < 256) {
        emitBytes((uint8_t)shortCode, (uint8_t)constant);
        return;
    }
    emitBytes((uint8_t)longCode, (uint8_t)(constant & 0xFF));
    emitBytes((uint8_t)(constant >> 8 & 0xFF), (uint8_t)(constant >> 16 & 0xFF));
}
static void emitConstant(Value value) {
    int constant = addConstant(currentChunk(), value);
    emitConstantOps(OP_CONSTANT, OP_LONG_CONSTANT, constant);
}
static void endCompiler() {
    emitReturn();
#ifdef DEBUG_PRINT_CODE
    if (!parser.hadError) {
        disassembleChunk(currentChunk(), "code");
    }
#endif
}

static uint32_t identifierConstant(Token* name) {
    ObjString* string = copyString(name->start, name->length);
    Value value;
    if (tableGet(&identifierStrings, string, &value)) {
        return (uint32_t)(AS_NUMBER(value));
    }

    uint32_t constant = addConstant(currentChunk(), OBJ_VAL(copyString(name->start, name->length)));
    value = NUMBER_VAL(addConstant(currentChunk(), OBJ_VAL(copyString(name->start, name->length))));
    tableSet(&identifierStrings, string, NUMBER_VAL(constant));
    return constant;
}

static void expression();
static void statement();
static void declaration();
static ParseRule* getRule(TokenType type);

static void parsePrecedence(Precedence precedence) {
    advance();
    ParseFn prefixRule = getRule(parser.previous.type)->prefix;
    if (prefixRule == nullptr) {
        error("Expect expression.");
        return;
    }
    bool canAssign = (precedence <= PREC_ASSIGNMENT);
    prefixRule(canAssign);

    while (precedence <= getRule(parser.current.type)->precedence) {
        advance();
        ParseFn infixRule = getRule(parser.previous.type)->infix;
        infixRule(canAssign);
    }
    if (canAssign && match(TOKEN_EQUAL)) {
        error("Invalid assignment target.");
    }
}
static uint32_t parseVariable(char const* errorMessage) {
    consume(TOKEN_IDENTIFIER, errorMessage);
    return identifierConstant(&parser.previous);
}
static void defineVariable(uint32_t global) {
    emitConstantOps(OP_DEFINE_GLOBAL, OP_DEFINE_GLOBAL_LONG, global);
}

static void printStatement() {
    expression();
    consume(TOKEN_SEMICOLON, "Expect ';' after value.");
    emitByte(OP_PRINT);
}
static void expressionStatement() {
    expression();
    consume(TOKEN_SEMICOLON, "Expect ';' after expression.");
    emitByte(OP_POP);
}
static void statement() {
    if (match(TOKEN_PRINT)) {
        printStatement();
    } else {
        expressionStatement();
    }
}


static void varDeclaration() {
    uint32_t global = parseVariable("Expect variable name.");

    if (match(TOKEN_EQUAL)) {
        expression();
    } else {
        emitByte(OP_NIL);
    }
    consume(TOKEN_SEMICOLON, "Expect ';' after variable declaration.");

    defineVariable(global);
}
static void declaration() {
    if (match(TOKEN_VAR)) {
        varDeclaration();
    } else {
        statement();
    }
    if (parser.panicMode) synchronize();
}


static void expression() {
    parsePrecedence(PREC_ASSIGNMENT);
}
static void ternary(bool canAssign) {
    parsePrecedence(PREC_ASSIGNMENT);
    consume(TOKEN_COLON, "Expect ':' after the true branch of conditional operator");
    parsePrecedence(PREC_ASSIGNMENT);

    emitByte(OP_TERNARY);
}
static void binary(bool canAssign) {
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
static void unary(bool canAssign) {
    TokenType operatorType = parser.previous.type;

    parsePrecedence(PREC_UNARY);

    switch (operatorType) {
        case TOKEN_MINUS: { emitByte(OP_NEGATE); break; }
        case TOKEN_BANG: { emitByte(OP_NOT); break; }
        default: return;
    }
}
static void number(bool canAssign) {
    double value = strtod(parser.previous.start, nullptr);
    emitConstant(NUMBER_VAL(value));
}
static void string(bool canAssign) {
    emitConstant(OBJ_VAL(copyString(parser.previous.start + 1, parser.previous.length - 2)));
}
static void namedVariable(Token name, bool canAssign) {
    uint32_t arg = identifierConstant(&name);

    if (canAssign && match(TOKEN_EQUAL)) {
        expression();
        emitConstantOps(OP_SET_GLOBAL, OP_SET_GLOBAL_LONG, arg);
    } else {
        emitConstantOps(OP_GET_GLOBAL, OP_GET_GLOBAL_LONG, arg);
    }
}
static void variable(bool canAssign) {
    namedVariable(parser.previous, canAssign);
}
static void literal(bool canAssign) {
    switch (parser.previous.type) {
        case TOKEN_NIL: emitByte(OP_NIL); break;
        case TOKEN_TRUE: emitByte(OP_TRUE); break;
        case TOKEN_FALSE: emitByte(OP_FALSE); break;
        default: return;
    }
}
static void grouping(bool canAssign) {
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
        [TOKEN_EQUAL]         = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_EQUAL_EQUAL]   = {nullptr,     binary,    PREC_EQUALITY},
        [TOKEN_GREATER]       = {nullptr,     binary,    PREC_COMPARISON},
        [TOKEN_GREATER_EQUAL] = {nullptr,     binary,    PREC_COMPARISON},
        [TOKEN_LESS]          = {nullptr,     binary,    PREC_COMPARISON},
        [TOKEN_LESS_EQUAL]    = {nullptr,     binary,    PREC_COMPARISON},
        [TOKEN_COLON]         = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_QUESTION]      = {nullptr,     ternary,   PREC_TERNARY},
        [TOKEN_IDENTIFIER]    = {variable,    nullptr,   PREC_NONE},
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
    initTable(&identifierStrings);

    advance();
    while (!match(TOKEN_EOF)) {
        declaration();
    }

    freeTable(&identifierStrings);
    endCompiler();
    return !parser.hadError;
}