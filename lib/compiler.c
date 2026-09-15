//
// Created by stefan on 3/28/26.
//

#include "compiler.h"
#ifdef DEBUG_PRINT_CODE
#include "debug.h"
#endif
#include "memory.h"
#include "scanner.h"
#include "vm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    Token current;
    Token previous;
    bool hadError;
    bool panicMode;
} Parser;

typedef struct {
    Token name;
    int depth;
    bool constant;
    bool isCaptured;
} Local;

typedef struct {
    int depth;
    int startPosition;
} LoopInfo;

typedef enum {
    TYPE_FUNCTION,
    TYPE_INITIALIZER,
    TYPE_METHOD,
    TYPE_SCRIPT
} FunctionType;

typedef struct {
    uint8_t index;
    bool isLocal;
} Upvalue;

typedef struct Compiler {
    struct Compiler* enclosing;

    ObjFunction* function;
    FunctionType type;

    Local locals[UINT8_COUNT];
    int localCount;
    int scopeDepth;
    LoopInfo loopInfo;

    Upvalue upvalues[UINT8_COUNT];
} Compiler;

typedef struct ClassCompiler {
    struct ClassCompiler* enclosing;
    bool hasSuperclass;
} ClassCompiler;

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
Compiler* current = nullptr;
ClassCompiler* currentClass = nullptr;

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
static Token syntheticToken(const char* text) {
    Token token;
    token.start = text;
    token.length = (int)strlen(text);
    return token;
}

static Chunk* currentChunk() {
    return &current->function->chunk;
}

static int identifierConstant(Token const* name, bool isConstant) {
    ObjString* string = copyString(name->start, name->length);
    Value val;
    if (tableGet(&vm.globalNames, string, &val)) {
        return (int)AS_NUMBER(val);
    }
    tableSet(&vm.globalNames, string, NUMBER_VAL(vm.globalVals.size));
    writeValueArray(&vm.globalVals, EMPTY_VAL);
    writeValueArray(&vm.globalVarNames, OBJ_VAL(copyString(name->start, name->length)));
    return vm.globalVals.size - 1;
}
static bool identifiersEqual(Token const* a, Token const* b) {
    if (a->length != b->length) return false;
    return memcmp(a->start, b->start, a->length) == 0;
}
static int resolveLocal(Compiler const* compiler, Token const* name) {
    for (int idx = compiler->localCount - 1; idx >= 0; --idx) {
        Local const* local = &compiler->locals[idx];
        if (identifiersEqual(name, &local->name)) {
            if (local->depth == -1) {
                error("Can't read local variable in its own initializer.");
            }
            return idx;
        }
    }
    return -1;
}
static int addUpvalue(Compiler* compiler, uint8_t index, bool isLocal) {
    int upvalueCount = compiler->function->upvalueCount;

    for (int i = 0; i < upvalueCount; i++) {
        Upvalue const* upvalue = &compiler->upvalues[i];
        if (upvalue->index == index && upvalue->isLocal == isLocal) {
            return i;
        }
    }

    if (upvalueCount == UINT8_COUNT) {
        error("Too many closure variables in function.");
        return 0;
    }

    compiler->upvalues[upvalueCount].isLocal = isLocal;
    compiler->upvalues[upvalueCount].index = index;
    return compiler->function->upvalueCount++;
}
static int resolveUpvalue(Compiler* compiler, Token const* name) {
    if (compiler->enclosing == nullptr) return -1;

    int local = resolveLocal(compiler->enclosing, name);
    if (local != -1) {
        compiler->enclosing->locals[local].isCaptured = true;
        return addUpvalue(compiler, local, true);
    }

    int upvalue = resolveUpvalue(compiler->enclosing, name);
    if (upvalue != -1) {
        return addUpvalue(compiler, upvalue, false);
    }

    return -1;
}
static void addLocal(Token name, bool isConstant) {
    if (current->localCount == UINT8_COUNT) {
        error("Too many local variables in function.");
        return;
    }

    Local* newLocal = &current->locals[current->localCount++];
    newLocal->name = name;
    newLocal->depth = -1;
    newLocal->constant = isConstant;
    newLocal->isCaptured = false;
}
static void declareVariable(bool isConstant) {
    if (current->scopeDepth == 0) return;

    Token const* name = &parser.previous;
    for (int idx = current->localCount - 1; idx >= 0; --idx) {
        Local const* local = &current->locals[idx];
        if (local->depth != -1 && local->depth < current->scopeDepth) {
            break;
        }
        if (identifiersEqual(name, &local->name)) {
            error("Already a variable with this name in this scope.");
        }
    }

    addLocal(*name, isConstant);
}
static void markInitialized() {
    if (current->scopeDepth == 0) return;
    current->locals[current->localCount - 1].depth = current->scopeDepth;
}

static void patchJump(int offset) {
    int jump = currentChunk()->size - offset - 2;
    if (jump > UINT16_MAX) {
        error("Too much code to jump over");
    }

    currentChunk()->code[offset] = jump & 0xFF;
    currentChunk()->code[offset + 1] = (jump >> 8) & 0xFF;
}

static void emitByte(uint8_t byte) {
    writeChunk(currentChunk(), byte, parser.previous.line);
}
static void emitBytes(uint8_t byte1, uint8_t byte2) {
    emitByte(byte1);
    emitByte(byte2);
}
static void emitReturn() {
    if (current->type == TYPE_INITIALIZER) {
        emitBytes(OP_GET_LOCAL, 0);
    } else {
        emitByte(OP_NIL);
    }
    emitByte(OP_RETURN);
}
static void emitConstantOps(OpCode shortCode, OpCode longCode, int constant) {
    if (constant < 256) {
        emitBytes((uint8_t)shortCode, (uint8_t)constant);
        return;
    }
    emitBytes((uint8_t)longCode, (uint8_t)(constant & 0xFF));
    emitBytes((uint8_t)(constant >> 8 & 0xFF), (uint8_t)(constant >> 16 & 0xFF));
}
static void emitConstant(Value value) {
    int constant = addConstant(currentChunk(), value);
    if (constant > UINT24_COUNT) {
        error("Too many constants in one chunk.");
        return;
    }
    emitConstantOps(OP_CONSTANT, OP_LONG_CONSTANT, constant);
}
static int emitJump(uint8_t instruction) {
    emitByte(instruction);
    emitByte(0xFF);
    emitByte(0xFF);
    return currentChunk()->size - 2;
}
static void emitLoop(int loopStart) {
    emitByte(OP_LOOP);

    int offset = currentChunk()->size - loopStart + 2;
    if (offset > UINT16_MAX) error("Loop body too large.");

    emitByte((uint8_t)(offset & 0xFF));
    emitByte((uint8_t)((offset >> 8) & 0xFF));
}

static void initCompiler(Compiler* compiler, FunctionType type) {
    compiler->enclosing = current;
    compiler->function = nullptr;
    compiler->type = type;
    compiler->localCount = 0;
    compiler->scopeDepth = 0;
    compiler->loopInfo.depth = -1;
    compiler->loopInfo.startPosition = 0;
    compiler->function = newFunction();
    current = compiler;
    if (type != TYPE_SCRIPT) {
        current->function->name = copyString(parser.previous.start, parser.previous.length);
    }

    Local* local = &current->locals[current->localCount++];
    local->depth = 0;
    local->constant = true;
    local->isCaptured = false;
    if (type != TYPE_FUNCTION) {
        local->name.start = "this";
        local->name.length = 4;
    } else {
        local->name.start = "";
        local->name.length = 0;
    }
}
static ObjFunction* endCompiler() {
    emitReturn();
    ObjFunction* function = current->function;
#ifdef DEBUG_PRINT_CODE
    if (!parser.hadError) {
        disassembleChunk(currentChunk(), function->name != nullptr ? function->name->chars : "<script>");
    }
#endif
    current = current->enclosing;
    return function;
}

static void beginScope() { ++current->scopeDepth; }
static void endScope() {
    --current->scopeDepth;

    while (current->localCount > 0 &&
        current->locals[current->localCount - 1].depth > current->scopeDepth) {
        if (current->locals[current->localCount - 1].isCaptured) {
            emitByte(OP_CLOSE_UPVALUE);
        } else {
            emitByte(OP_POP);
        }
        --current->localCount;
    }
}

static void expression();
static void statement();
static void declaration();
static void varDeclaration();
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
static int parseVariable(char const* errorMessage, bool isConstant) {
    consume(TOKEN_IDENTIFIER, errorMessage);

    declareVariable(isConstant);
    if (current->scopeDepth > 0) return 0;

    return identifierConstant(&parser.previous, isConstant);
}
static void defineVariable(int global) {
    if (current->scopeDepth > 0) {
        markInitialized();
        return;
    }
    emitConstantOps(OP_DEFINE_GLOBAL, OP_DEFINE_GLOBAL_LONG, global);
}
static void namedVariable(Token name, bool canAssign) {
    uint8_t getOp;
    uint8_t setOp;
    int arg = resolveLocal(current, &name);
    bool isConstantValue = false;

    if (arg != -1) {
        getOp = OP_GET_LOCAL;
        setOp = OP_SET_LOCAL;
        if (current->locals[arg].constant) {
            isConstantValue = true;
        }
    } else if ((arg = resolveUpvalue(current, &name)) != -1) {
        getOp = OP_GET_UPVALUE;
        setOp = OP_SET_UPVALUE;
    } else {
        arg = identifierConstant(&name, false);
        getOp = OP_GET_GLOBAL;
        setOp = OP_SET_GLOBAL;
        if (AS_BOOL(vm.globalVals.values[arg])) {
            isConstantValue = true;
        }
    }

    if (canAssign && match(TOKEN_EQUAL)) {
        if (isConstantValue) {
            error("Cannot assign to value.");
        }

        expression();
        emitConstantOps(setOp, setOp + 1, arg);
    } else {
        emitConstantOps(getOp, getOp + 1, arg);
    }
}
static uint8_t argumentList() {
    uint8_t argCount = 0;
    if (!check(TOKEN_RIGHT_PAREN)) {
        do {
            expression();
            if (argCount == 255) {
                error("Can't have more than 255 arguments.");
            }
            ++argCount;
        } while(match(TOKEN_COMMA));
    }
    consume(TOKEN_RIGHT_PAREN, "Expect ')' after arguments.");
    return argCount;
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
static void ifStatement() {
    consume(TOKEN_LEFT_PAREN, "Expect '(' after 'if'.");
    expression();
    consume(TOKEN_RIGHT_PAREN, "Expect ')' after condition.");

    int thenJump = emitJump(OP_JUMP_IF_FALSE);
    emitByte(OP_POP);
    statement();

    int elseJump = emitJump(OP_JUMP);
    patchJump(thenJump);
    emitByte(OP_POP);
    if (match(TOKEN_ELSE)) statement();
    patchJump(elseJump);
}
static void whileStatement() {
    int loopStart = currentChunk()->size;

    consume(TOKEN_LEFT_PAREN, "Expect '(' after 'while'.");
    expression();
    consume(TOKEN_RIGHT_PAREN, "Expect ')' after condition.");

    int exitJump = emitJump(OP_JUMP_IF_FALSE);
    emitByte(OP_POP);

    LoopInfo loopInfo = current->loopInfo;
    current->loopInfo.depth = current->scopeDepth;
    current->loopInfo.startPosition = loopStart;

    statement();

    current->loopInfo = loopInfo;

    emitLoop(loopStart);

    patchJump(exitJump);
    emitByte(OP_POP);
}
static void forStatement() {
    beginScope();

    consume(TOKEN_LEFT_PAREN, "Expect '(' after 'for'.");

    if (match(TOKEN_SEMICOLON)) {
        //empty on purpose, signals for without initial statement
    }
    else if (match(TOKEN_VAR) || match(TOKEN_VAL)) {
        varDeclaration();
    } else {
        expressionStatement();
    }

    int loopStart = currentChunk()->size;
    int exitJump = -1;
    if (!match(TOKEN_SEMICOLON)) {
        expression();
        consume(TOKEN_SEMICOLON, "Expect ';' after loop condition.");

        exitJump = emitJump(OP_JUMP_IF_FALSE);
        emitByte(OP_POP);
    }

    if (!match(TOKEN_RIGHT_PAREN)) {
        int bodyJump = emitJump(OP_JUMP);
        int incrementStart = currentChunk()->size;
        expression();
        emitByte(OP_POP);
        consume(TOKEN_RIGHT_PAREN, "Expect ')' after for clauses.");

        emitLoop(loopStart);
        loopStart = incrementStart;
        patchJump(bodyJump);
    }

    LoopInfo loopInfo = current->loopInfo;
    current->loopInfo.depth = current->scopeDepth;
    current->loopInfo.startPosition = loopStart;
    statement();
    current->loopInfo = loopInfo;

    emitLoop(loopStart);

    if (exitJump != -1) {
        patchJump(exitJump);
        emitByte(OP_POP);
    }

    endScope();
}
static void switchStatement() {
    int const MAX_LABEL_COUNT = 256;

    enum {
        NONE, CASE, DEFAULT
    } state = NONE;

    int labelsToPatch[MAX_LABEL_COUNT];
    int currLabelCount = 0;
    int lastCaseJump = -1;

    consume(TOKEN_LEFT_PAREN, "Expect '(' after switch.");
    expression();
    consume(TOKEN_RIGHT_PAREN, "Expect ')' after switch expression.");
    consume(TOKEN_LEFT_BRACE, "Expect '{' after switch clause.");

    while (!check(TOKEN_RIGHT_BRACE) && !check(TOKEN_EOF)) {
        TokenType lastType = TOKEN_ERROR;
        if (match(TOKEN_DEFAULT) || match(TOKEN_CASE)) {
            lastType = parser.previous.type;
            if (state == CASE) {
                labelsToPatch[currLabelCount++] = emitJump(OP_JUMP);
                patchJump(lastCaseJump);
                emitByte(OP_POP);
            }
        }
        if (lastType == TOKEN_DEFAULT) {
            if (state == DEFAULT) error("Cannot have default more than 1 time in switch.");

            state = DEFAULT;
            consume(TOKEN_COLON, "Expect ':' after default.");
            statement();
            continue;
        }
        if (lastType == TOKEN_CASE) {
            if (state == DEFAULT) error("Default should be the last label in a switch.");

            state = CASE;
            if (currLabelCount >= MAX_LABEL_COUNT) error("Too many labels in switch.");

            emitByte(OP_DUP);
            expression();
            consume(TOKEN_COLON, "Expect ':' after case value.");

            emitByte(OP_EQUAL);
            lastCaseJump = emitJump(OP_JUMP_IF_FALSE);

            continue;
        }
        if (state == NONE) {
            errorAtCurrent("Cannot have statements prior to any labels.");
        }
        statement();
    }
    consume(TOKEN_RIGHT_BRACE, "Expect '}' after switch labels.");

    if (state == CASE) {
        patchJump(lastCaseJump);
    }

    for (int idx = 0; idx < currLabelCount; ++idx) {
        patchJump(labelsToPatch[idx]);
    }
    emitByte(OP_POP);
}
static void continueStatement() {
    if (current->loopInfo.depth == -1) error("Continue statement cannot be outside a loop.");
    consume(TOKEN_SEMICOLON, "Expect ';' after continue.");

    int localCount = current->localCount;

    while (localCount != 0 &&
           current->locals[localCount - 1].depth > current->loopInfo.depth) {
        emitByte(OP_POP);
        --localCount;
    }
    emitLoop(current->loopInfo.startPosition);


}
static void returnStatement() {
    if (current->type == TYPE_SCRIPT) {
        error("Can't return from top-level code.");
    }
    if (match(TOKEN_SEMICOLON)) {
        emitReturn();
    } else if (current->type == TYPE_INITIALIZER) {
        error("Can't return a value from an initializer.");
    } else {
        expression();
        consume(TOKEN_SEMICOLON, "Expect ';' after return value.");
        emitByte(OP_RETURN);
    }
}
static void block() {
    while (!check(TOKEN_RIGHT_BRACE) && !check(TOKEN_EOF)) {
        declaration();
    }
    consume(TOKEN_RIGHT_BRACE, "Expect '}' after block.");
}

static void function(FunctionType type) {
    Compiler compiler;
    initCompiler(&compiler, type);
    beginScope();

    consume(TOKEN_LEFT_PAREN, "Expect '(' after function name.");
    if (!check(TOKEN_RIGHT_PAREN)) {
        do {
            ++current->function->arity;
            if (current->function->arity > 255) {
                errorAtCurrent("Can't have more than 255 parameters.");
            }
            int constant = parseVariable("Expect parameter name.", false /*Maybe true?*/);
            defineVariable(constant);
        } while(match(TOKEN_COMMA));
    }
    consume(TOKEN_RIGHT_PAREN, "Expect ')' after parameters.");

    consume(TOKEN_LEFT_BRACE, "Expect '{' before function body.");
    block();

    ObjFunction* function = endCompiler();
    int functionId = addConstant(currentChunk(), OBJ_VAL(function));
    emitConstantOps(OP_CLOSURE, OP_CLOSURE_LONG, functionId);

    for (int idx = 0; idx < function->upvalueCount; ++idx) {
        emitByte(compiler.upvalues[idx].isLocal ? 1 : 0);

        int constant = compiler.upvalues[idx].index;
        emitByte((uint8_t)(constant & 0xFF));
    }
}
static void method() {
    consume(TOKEN_IDENTIFIER, "Expect method name.");
    int nameConstant = addConstant(currentChunk(), OBJ_VAL(copyString(parser.previous.start, parser.previous.length)));

    FunctionType type = TYPE_METHOD;
    if (parser.previous.length == 4 && memcmp(parser.previous.start, "init", 4) == 0) {
        type = TYPE_INITIALIZER;
    }
    function(type);
    emitConstantOps(OP_METHOD, OP_METHOD_LONG, nameConstant);
}

static void statement() {
    if (match(TOKEN_PRINT)) {
        printStatement();
    } else if (match(TOKEN_IF)) {
        ifStatement();
    } else if (match(TOKEN_WHILE)) {
        whileStatement();
    } else if (match(TOKEN_FOR)) {
        forStatement();
    } else if (match(TOKEN_SWITCH)) {
        switchStatement();
    } else if (match(TOKEN_CONTINUE)) {
        continueStatement();
    } else if (match(TOKEN_RETURN)) {
        returnStatement();
    } else if (match(TOKEN_LEFT_BRACE)) {
        beginScope();
        block();
        endScope();
    } else {
        expressionStatement();
    }
}

static void varDeclaration() {
    bool isConstant = (parser.previous.type == TOKEN_VAL);
    int global = parseVariable("Expect variable name.", isConstant);

    if (match(TOKEN_EQUAL)) {
        expression();
    } else {
        emitByte(OP_NIL);
    }
    consume(TOKEN_SEMICOLON, "Expect ';' after variable declaration.");

    defineVariable(global);
}
static void funDeclaration() {
    uint8_t global = parseVariable("Expect function name.", true);
    markInitialized();
    function(TYPE_FUNCTION);
    defineVariable(global);
}
static void classDeclaration() {
    consume(TOKEN_IDENTIFIER, "Expect class name.");
    Token className = parser.previous;

    int nameConstant = addConstant(currentChunk(), OBJ_VAL(copyString(className.start, className.length)));
    declareVariable(true);

    emitConstantOps(OP_CLASS, OP_CLASS_LONG, nameConstant);
    if (current->scopeDepth == 0)
        defineVariable(identifierConstant(&parser.previous, true));
    else
        defineVariable(0);

    ClassCompiler classCompiler;
    classCompiler.enclosing = currentClass;
    classCompiler.hasSuperclass = false;
    currentClass = &classCompiler;

    if (match(TOKEN_LESS)) {
        consume(TOKEN_IDENTIFIER, "Expect superclass name.");
        namedVariable(parser.previous, false);

        if (identifiersEqual(&parser.previous, &className)) {
            error("A class can't inherit from itself.");
        }

        beginScope();
        addLocal(syntheticToken("super"), true);
        defineVariable(0);

        namedVariable(className, false);
        emitByte(OP_INHERIT);
        classCompiler.hasSuperclass = true;
    }

    namedVariable(className, false);
    consume(TOKEN_LEFT_BRACE, "Expect '{' before class body.");
    while (!check(TOKEN_RIGHT_BRACE) && !check(TOKEN_EOF)) {
        method();
    }
    consume(TOKEN_RIGHT_BRACE, "Expect '}' after class body.");
    emitByte(OP_POP);

    if (classCompiler.hasSuperclass) {
        endScope();
    }

    currentClass = currentClass->enclosing;
}
static void declaration() {
    if (match(TOKEN_VAR) || match(TOKEN_VAL)) {
        varDeclaration();
    } else if (match(TOKEN_FUN)) {
        funDeclaration();
    } else if (match(TOKEN_CLASS)) {
        classDeclaration();
    } else {
        statement();
    }
    if (parser.panicMode) synchronize();
}


static void expression() {
    parsePrecedence(PREC_ASSIGNMENT);
}
static void ternary([[maybe_unused]] bool canAssign) {
    parsePrecedence(PREC_ASSIGNMENT);
    consume(TOKEN_COLON, "Expect ':' after the true branch of conditional operator");
    parsePrecedence(PREC_ASSIGNMENT);

    emitByte(OP_TERNARY);
}
static void and_([[maybe_unused]] bool canAssign) {
    int endJump = emitJump(OP_JUMP_IF_FALSE);

    emitByte(OP_POP);
    parsePrecedence(PREC_AND);

    patchJump(endJump);
}
static void or_([[maybe_unused]] bool canAssign) {
    int elseJump = emitJump(OP_JUMP_IF_FALSE);
    int endJump = emitJump(OP_JUMP);

    patchJump(elseJump);
    emitByte(OP_POP);

    parsePrecedence(PREC_OR);
    patchJump(endJump);
}
static void binary([[maybe_unused]] bool canAssign) {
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
static void unary([[maybe_unused]] bool canAssign) {
    TokenType operatorType = parser.previous.type;

    parsePrecedence(PREC_UNARY);

    switch (operatorType) {
        case TOKEN_MINUS: { emitByte(OP_NEGATE); break; }
        case TOKEN_BANG: { emitByte(OP_NOT); break; }
        default: return;
    }
}
static void call([[maybe_unused]] bool canAssign) {
    uint8_t argCount = argumentList();
    emitBytes(OP_CALL, argCount);
}
static void dot(bool canAssign) {
    consume(TOKEN_IDENTIFIER, "Expect property name after '.'.");
    int name = addConstant(currentChunk(), OBJ_VAL(copyString(parser.previous.start, parser.previous.length)));

    if (canAssign && match(TOKEN_EQUAL)) {
        expression();
        emitConstantOps(OP_SET_PROPERTY, OP_SET_PROPERTY_LONG, name);
    } else if (match(TOKEN_LEFT_PAREN)) {
        uint8_t argCount = argumentList();
        emitConstantOps(OP_INVOKE, OP_INVOKE_LONG, name);
        emitByte(argCount);
    } else {
        emitConstantOps(OP_GET_PROPERTY, OP_GET_PROPERTY_LONG, name);
    }
}
static void number([[maybe_unused]] bool canAssign) {
    double value = strtod(parser.previous.start, nullptr);
    emitConstant(NUMBER_VAL(value));
}
static void string([[maybe_unused]] bool canAssign) {
    emitConstant(OBJ_VAL(copyString(parser.previous.start + 1, parser.previous.length - 2)));
}
static void variable(bool canAssign) {
    namedVariable(parser.previous, canAssign);
}
static void literal([[maybe_unused]] bool canAssign) {
    switch (parser.previous.type) {
        case TOKEN_NIL: emitByte(OP_NIL); break;
        case TOKEN_TRUE: emitByte(OP_TRUE); break;
        case TOKEN_FALSE: emitByte(OP_FALSE); break;
        default: return;
    }
}
static void grouping([[maybe_unused]] bool canAssign) {
    expression();
    consume(TOKEN_RIGHT_PAREN, "Expect ')' after expression");
}
static void thisLit([[maybe_unused]] bool canAssign) {
    if (currentClass == nullptr) {
        error("Can't use 'this' outside of a class.");
        return;
    }
    variable(false);
}
static void super([[maybe_unused]] bool canAssign) {
    if (currentClass == nullptr) {
        error("Can't use 'super' outside of a class.");
    } else if (!currentClass->hasSuperclass) {
        error("Can't use 'super' in a class with no superclass.");
    }

    consume(TOKEN_DOT, "Expect '.' after 'super'.");
    consume(TOKEN_IDENTIFIER, "Expect superclass method name.");
    int name = addConstant(currentChunk(), OBJ_VAL(copyString(parser.previous.start, parser.previous.length)));

    namedVariable(syntheticToken("this"), false);

    if (match(TOKEN_LEFT_PAREN)) {
        uint8_t argCount = argumentList();
        namedVariable(syntheticToken("super"), false);
        emitConstantOps(OP_SUPER_INVOKE, OP_SUPER_INVOKE_LONG, name);
        emitByte(argCount);
    } else {
        namedVariable(syntheticToken("super"), false);
        emitConstantOps(OP_GET_SUPER, OP_GET_SUPER_LONG, name);
    }
}

ParseRule rules[] = {
        [TOKEN_LEFT_PAREN]    = {grouping,    call,      PREC_CALL},
        [TOKEN_RIGHT_PAREN]   = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_LEFT_BRACE]    = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_RIGHT_BRACE]   = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_COMMA]         = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_DOT]           = {nullptr,     dot,       PREC_CALL},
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
        [TOKEN_AND]           = {nullptr,     and_,      PREC_AND},
        [TOKEN_CASE]          = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_CLASS]         = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_CONTINUE]      = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_ELSE]          = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_FALSE]         = {literal,     nullptr,   PREC_NONE},
        [TOKEN_FOR]           = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_FUN]           = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_IF]            = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_NIL]           = {literal,     nullptr,   PREC_NONE},
        [TOKEN_OR]            = {nullptr,     or_,       PREC_OR},
        [TOKEN_PRINT]         = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_RETURN]        = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_SUPER]         = {super,       nullptr,   PREC_NONE},
        [TOKEN_SWITCH]        = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_THIS]          = {thisLit,     nullptr,   PREC_NONE},
        [TOKEN_TRUE]          = {literal,     nullptr,   PREC_NONE},
        [TOKEN_VAR]           = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_VAL]           = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_WHILE]         = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_ERROR]         = {nullptr,     nullptr,   PREC_NONE},
        [TOKEN_EOF]           = {nullptr,     nullptr,   PREC_NONE},
};
static ParseRule* getRule(TokenType type) { return &rules[type]; }


ObjFunction* compile(char const* source) {
    initScanner(source);
    Compiler compiler;
    initCompiler(&compiler, TYPE_SCRIPT);
    parser.hadError = false;
    parser.panicMode = false;

    advance();
    while (!match(TOKEN_EOF)) {
        declaration();
    }

    ObjFunction* function = endCompiler();
    return parser.hadError ? nullptr : function;
}

void markCompilerRoots() {
    Compiler* compiler = current;
    while (compiler != nullptr) {
        markObject((Obj*)compiler->function);
        compiler = compiler->enclosing;
    }
}