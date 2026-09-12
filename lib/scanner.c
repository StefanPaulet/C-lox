//
// Created by stefan on 3/28/26.
//

#include "common.h"
#include "scanner.h"
#include <string.h>

typedef struct {
    const char* start;
    const char* current;
    int line;
} Scanner;

Scanner scanner;

static bool isAtEnd() { return *scanner.current == '\0'; }

static Token makeToken(TokenType type) {
    Token token = {
        .type = type,
        .start = scanner.start,
        .length = (int)(scanner.current - scanner.start),
        .line = scanner.line
    };
    return token;
}

static Token errorToken(char const* message) {
    Token token = {
        .type = TOKEN_ERROR,
        .start = message,
        .length = (int)strlen(message),
        .line = scanner.line
    };
    return token;
}

static char advance() { return *scanner.current++; }

static char peek() { return *scanner.current; }

static char peekNext() {
    if (isAtEnd()) return '\0';
    return *(scanner.current + 1);
}

static bool match(char expected) {
    if (isAtEnd()) return false;
    if (*scanner.current != expected) return false;
    ++scanner.current;
    return true;
}

static bool isDigit(char c) { return c >= '0' && c <= '9'; }
static bool isAlpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }

static void skipWhitespace() {
    while (true) {
        char c = peek();
        switch (c) {
            case '\n': {
                scanner.line++;
                [[fallthrough]];
            }
            case ' ':
            case '\t':
            case '\r': {
                advance();
                break;
            }
            case '/': {
                if (peekNext() == '/') {
                    while (peek() != '\n' && !isAtEnd()) advance();
                } else {
                    return;
                }
                break;
            }
            default: return;
        }
    }
}

static Token string() {
    while (peek() != '"' && !isAtEnd()) {
        if (peek() == '\n') ++scanner.line;
        advance();
    }
    if (isAtEnd()) return errorToken("Unterminated string.");

    advance();
    return makeToken(TOKEN_STRING);
}

static Token number() {
    while (isDigit(peek())) {
        advance();
    }
    if (peek() == '.' && isDigit(peekNext())) {
        advance(); //go over '.'

        while (isDigit(peek())) advance();
    }

    return makeToken(TOKEN_NUMBER);
}

static TokenType checkKeyword(int start, int length, char const* rest, TokenType type) {
    if (scanner.current - scanner.start == start + length &&
        memcmp(scanner.start + start, rest, length) == 0) {
        return type;
    }
    return TOKEN_IDENTIFIER;
}

static TokenType identifierType() {
    switch (*scanner.start) {
        case 'a': return checkKeyword(1, 2, "nd", TOKEN_AND);
        case 'c': {
            if (scanner.current - scanner.start > 1) {
                switch (*(scanner.start + 1)) {
                    case 'a': return checkKeyword(2, 2, "se", TOKEN_CASE);
                    case 'l': return checkKeyword(2, 3, "ass", TOKEN_CLASS);
                    case 'o': return checkKeyword(2, 6, "ntinue", TOKEN_CONTINUE);
                    default: break;
                }
            }
        }
        case 'd': return checkKeyword(1, 6, "efault", TOKEN_DEFAULT);
        case 'e': return checkKeyword(1, 3, "lse", TOKEN_ELSE);
        case 'f': {
            if (scanner.current - scanner.start > 1) {
                switch (*(scanner.start + 1)) {
                    case 'a': return checkKeyword(2, 3, "lse", TOKEN_FALSE);
                    case 'o': return checkKeyword(2, 1, "r", TOKEN_FOR);
                    case 'u': return checkKeyword(2, 1, "n", TOKEN_FUN);
                    default: break;
                }
            }
            break;
        }
        case 'i': return checkKeyword(1, 1, "f", TOKEN_IF);
        case 'n': return checkKeyword(1, 2, "il", TOKEN_NIL);
        case 'o': return checkKeyword(1, 1, "r", TOKEN_OR);
        case 'p': return checkKeyword(1, 4, "rint", TOKEN_PRINT);
        case 'r': return checkKeyword(1, 5, "eturn", TOKEN_RETURN);
        case 's': {
            if (scanner.current - scanner.start > 1) {
                switch (*(scanner.start + 1)) {
                    case 'u': return checkKeyword(2, 3, "per", TOKEN_SUPER);
                    case 'w': return checkKeyword(2, 4, "itch", TOKEN_SWITCH);
                    default: break;
                }
            }
        }
        case 't': {
            if (scanner.current - scanner.start > 1) {
                switch (*(scanner.start + 1)) {
                    case 'h': return checkKeyword(2, 2, "is", TOKEN_THIS);
                    case 'r': return checkKeyword(2, 2, "ue", TOKEN_TRUE);
                    default: break;
                }
            }
            break;
        }
        case 'v': {
            if (scanner.current - scanner.start > 2) {
                if (*(scanner.start + 1) == 'a') {
                    switch (*(scanner.start + 2)) {
                        case 'l': return checkKeyword(3, 0, "", TOKEN_VAL);
                        case 'r': return checkKeyword(3, 0, "", TOKEN_VAR);
                        default: break;
                    }
                }
            }
            break;
        }
        case 'w': return checkKeyword(1, 4, "hile", TOKEN_WHILE);
        default: break;
    }
    return TOKEN_IDENTIFIER;
}

static Token identifier() {
    char c = peek();
    while (isAlpha(c) || isDigit(c)) {
        advance();
        c = peek();
    }
    return makeToken(identifierType());
}

Token scanToken() {
    skipWhitespace();
    scanner.start = scanner.current;

    if (isAtEnd()) return makeToken(TOKEN_EOF);

    char c = advance();
    
    if (isDigit(c)) return number();
    if (isAlpha(c)) return identifier();

    switch (c) {
        case '(': return makeToken(TOKEN_LEFT_PAREN);
        case ')': return makeToken(TOKEN_RIGHT_PAREN);
        case '{': return makeToken(TOKEN_LEFT_BRACE);
        case '}': return makeToken(TOKEN_RIGHT_BRACE);
        case ';': return makeToken(TOKEN_SEMICOLON);
        case ',': return makeToken(TOKEN_COMMA);
        case '.': return makeToken(TOKEN_DOT);
        case '-': return makeToken(TOKEN_MINUS);
        case '+': return makeToken(TOKEN_PLUS);
        case '/': return makeToken(TOKEN_SLASH);
        case '*': return makeToken(TOKEN_STAR);
        case ':': return makeToken(TOKEN_COLON);
        case '?': return makeToken(TOKEN_QUESTION);
        case '!':
            return makeToken(match('=') ? TOKEN_BANG_EQUAL : TOKEN_BANG);
        case '=':
            return makeToken(match('=') ? TOKEN_EQUAL_EQUAL : TOKEN_EQUAL);
        case '<':
            return makeToken(match('=') ? TOKEN_LESS_EQUAL : TOKEN_LESS);
        case '>':
            return makeToken(match('=') ? TOKEN_GREATER_EQUAL : TOKEN_GREATER);
        case '"': return string();
        default:
            break;
    }

    return errorToken("Unexpected character.");
}

void initScanner(char const* source) {
    scanner.start = source;
    scanner.current = source;
    scanner.line = 1;
}