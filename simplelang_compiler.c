#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdarg.h>

#define MAX_TOKEN_LEN 100
#define MAX_SYMBOLS 64
#define MAX_AST_NODES 128
#define MAX_CODE_SIZE 8192

#define SCRATCHPAD_VAR "_temp1"

// --- 1. LEXER IMPLEMENTATION ---

// Token Types
typedef enum {
    TOKEN_EOF = 0,
    TOKEN_INT,        // 'int' keyword
    TOKEN_IF,         // 'if' keyword
    TOKEN_IDENTIFIER, // a, b, c
    TOKEN_NUMBER,     // 10, 20, 30
    TOKEN_ASSIGN,     // =
    TOKEN_PLUS,       // +
    TOKEN_MINUS,      // -
    TOKEN_EQUAL_EQ,   // ==
    TOKEN_LPAREN,     // (
    TOKEN_RPAREN,     // )
    TOKEN_LBRACE,     // {
    TOKEN_RBRACE,     // }
    TOKEN_SEMICOLON,  // ;
    TOKEN_UNKNOWN
} TokenType;

// Token Structure
typedef struct {
    TokenType type;
    char text[MAX_TOKEN_LEN];
} Token;

// Global state for Lexer and Parser
FILE *inputFile;
Token currentToken;
int nextLabel = 0; // Global counter for assembly labels

// Symbol Table
typedef struct {
    char name[MAX_TOKEN_LEN];
} Symbol;

Symbol symbolTable[MAX_SYMBOLS];
int symbolCount = 0;

// Function to check if a variable exists. Returns 1 if found, 0 if not.
int symbolExists(const char *name) {
    for (int i = 0; i < symbolCount; i++) {
        if (strcmp(symbolTable[i].name, name) == 0) {
            return 1;
        }
    }
    return 0; // Not found
}

// Function to add a variable to the symbol table
void addSymbol(const char *name) {
    if (symbolExists(name)) {
        fprintf(stderr, "Error: Variable '%s' already declared.\n", name);
        exit(1);
    }
    if (symbolCount >= MAX_SYMBOLS) {
        fprintf(stderr, "Error: Symbol table overflow.\n");
        exit(1);
    }
    strcpy(symbolTable[symbolCount].name, name);
    symbolCount++;
}

// Lexer function: Gets the next token from the input file
void getNextToken() {
    int c;
    char *p = currentToken.text;
    *p = '\0';
    currentToken.type = TOKEN_UNKNOWN;

    // Skip whitespace and comments
    while (1) {
        c = fgetc(inputFile);
        if (c == EOF) {
            currentToken.type = TOKEN_EOF;
            return;
        }
        if (isspace(c)) continue;
        
        // Handle single-line comments //
        if (c == '/') {
            int next_c = fgetc(inputFile);
            if (next_c == '/') {
                // Skip until newline or EOF
                while ((c = fgetc(inputFile)) != '\n' && c != EOF);
                continue; // Continue skipping spaces/comments
            }
            ungetc(next_c, inputFile);
        }
        break; // Found a non-whitespace, non-comment character
    }

    // Identifiers and Keywords
    if (isalpha(c) || c == '_') { // Allow '_' for scratchpad var
        *p++ = c;
        while (isalnum(c = fgetc(inputFile)) || c == '_') {
            if ((p - currentToken.text) < MAX_TOKEN_LEN - 1) *p++ = c;
        }
        ungetc(c, inputFile);
        *p = '\0';

        if (strcmp(currentToken.text, "int") == 0) currentToken.type = TOKEN_INT;
        else if (strcmp(currentToken.text, "if") == 0) currentToken.type = TOKEN_IF;
        else currentToken.type = TOKEN_IDENTIFIER;
        return;
    }

    // Numbers
    if (isdigit(c)) {
        *p++ = c;
        while (isdigit(c = fgetc(inputFile))) {
            if ((p - currentToken.text) < MAX_TOKEN_LEN - 1) *p++ = c;
        }
        ungetc(c, inputFile); 
        *p = '\0';
        currentToken.type = TOKEN_NUMBER;
        return;
    }

    // Operators and Punctuation
    switch (c) {
        case '=':
            c = fgetc(inputFile);
            if (c == '=') { currentToken.type = TOKEN_EQUAL_EQ; strcpy(currentToken.text, "=="); }
            else { ungetc(c, inputFile); currentToken.type = TOKEN_ASSIGN; strcpy(currentToken.text, "="); }
            return;
        case '+': currentToken.type = TOKEN_PLUS; strcpy(currentToken.text, "+"); return;
        case '-': currentToken.type = TOKEN_MINUS; strcpy(currentToken.text, "-"); return;
        case '(': currentToken.type = TOKEN_LPAREN; strcpy(currentToken.text, "("); return;
        case ')': currentToken.type = TOKEN_RPAREN; strcpy(currentToken.text, ")"); return;
        case '{': currentToken.type = TOKEN_LBRACE; strcpy(currentToken.text, "{"); return;
        case '}': currentToken.type = TOKEN_RBRACE; strcpy(currentToken.text, "}"); return;
        case ';': currentToken.type = TOKEN_SEMICOLON; strcpy(currentToken.text, ";"); return;
        default: currentToken.type = TOKEN_UNKNOWN; currentToken.text[0] = (char)c; currentToken.text[1] = '\0'; return;
    }
}

// Helper to check if current token matches expected type, then advance
void expect(TokenType expected) {
    if (currentToken.type != expected) {
        fprintf(stderr, "Syntax Error: Expected token type %d, but found type %d ('%s')\n",
                expected, currentToken.type, currentToken.text);
        exit(1);
    }
    getNextToken();
}

// --- 2. PARSER AND AST IMPLEMENTATION ---

// AST Node Types
typedef enum {
    AST_PROGRAM,
    AST_DECLARATION,
    AST_ASSIGNMENT,
    AST_IF_STMT,
    AST_BINARY_OP,
    AST_NUMBER,
    AST_IDENTIFIER,
    AST_BLOCK // For 'if' body
} ASTNodeType;

// AST Node Structure
typedef struct ASTNode {
    ASTNodeType type;
    char val[MAX_TOKEN_LEN]; // Value for identifier/number/operator

    // Child pointers for structure
    struct ASTNode *left;
    struct ASTNode *right;
    struct ASTNode *next; // For sequential statements or blocks
    
    // Specific fields for IF statement
    struct ASTNode *condition;
    struct ASTNode *body;
} ASTNode;

ASTNode ast_nodes[MAX_AST_NODES];
int ast_node_count = 0;

// Function to create a new AST node
ASTNode *newASTNode(ASTNodeType type, const char *val) {
    if (ast_node_count >= MAX_AST_NODES) {
        fprintf(stderr, "Error: AST node pool overflow.\n");
        exit(1);
    }
    ASTNode *node = &ast_nodes[ast_node_count++];
    node->type = type;
    if (val) strcpy(node->val, val);
    node->left = node->right = node->next = node->condition = node->body = NULL;
    return node;
}

// Forward declarations for recursive descent
ASTNode *parseStatement();
ASTNode *parseExpression();
ASTNode *parseConditional();
ASTNode *parseTerm();
ASTNode *parseFactor();

// Grammar: factor -> NUMBER | IDENTIFIER | ( Expression )
ASTNode *parseFactor() {
    ASTNode *node = NULL;
    if (currentToken.type == TOKEN_NUMBER) {
        node = newASTNode(AST_NUMBER, currentToken.text);
        getNextToken();
        return node;
    }
    if (currentToken.type == TOKEN_IDENTIFIER) {
        // Check for undeclared variable
        if (!symbolExists(currentToken.text)) {
             fprintf(stderr, "Error: Variable '%s' used before declaration.\n", currentToken.text);
             exit(1);
        }
        node = newASTNode(AST_IDENTIFIER, currentToken.text);
        getNextToken();
        return node;
    }
    if (currentToken.type == TOKEN_LPAREN) {
        getNextToken(); // consume '('
        node = parseExpression();
        expect(TOKEN_RPAREN); // consume ')'
        return node;
    }
    fprintf(stderr, "Syntax Error: Expected factor (number, identifier, or '(') but got '%s'\n", currentToken.text);
    exit(1);
}

// Grammar: term -> factor
ASTNode *parseTerm() {
    return parseFactor();
}

// Grammar: expression -> term { ( + | - ) term }
ASTNode *parseExpression() {
    ASTNode *left = parseTerm();
    
    while (currentToken.type == TOKEN_PLUS || currentToken.type == TOKEN_MINUS) {
        char op_str[2] = {currentToken.text[0], '\0'};
        
        getNextToken(); // consume operator
        ASTNode *right = parseTerm();
        
        ASTNode *opNode = newASTNode(AST_BINARY_OP, op_str);
        opNode->left = left;
        opNode->right = right;
        left = opNode;
    }
    return left;
}

// Grammar: declaration -> int IDENTIFIER ;
ASTNode *parseDeclaration() {
    expect(TOKEN_INT); // consume 'int'
    
    if (currentToken.type != TOKEN_IDENTIFIER) {
        fprintf(stderr, "Syntax Error: Expected identifier after 'int'\n");
        exit(1);
    }

    // Add variable to symbol table
    addSymbol(currentToken.text);

    ASTNode *node = newASTNode(AST_DECLARATION, currentToken.text);
    getNextToken(); // consume identifier
    expect(TOKEN_SEMICOLON); // consume ';'
    return node;
}

// Grammar: assignment -> IDENTIFIER = Expression ;
ASTNode *parseAssignment() {
    if (!symbolExists(currentToken.text)) {
        fprintf(stderr, "Error: Assignment target variable '%s' not declared.\n", currentToken.text);
        exit(1);
    }
    
    ASTNode *target = newASTNode(AST_IDENTIFIER, currentToken.text);
    getNextToken(); // consume identifier
    
    expect(TOKEN_ASSIGN); // consume '='
    
    ASTNode *value = parseExpression();
    
    ASTNode *node = newASTNode(AST_ASSIGNMENT, NULL);
    node->left = target;
    node->right = value;
    
    expect(TOKEN_SEMICOLON); // consume ';'
    return node;
}

// Grammar: conditional -> ( Expression == Expression )
ASTNode *parseConditional() {
    expect(TOKEN_LPAREN); // consume '('
    
    ASTNode *left_expr = parseExpression();
    
    if (currentToken.type != TOKEN_EQUAL_EQ) {
        fprintf(stderr, "Syntax Error: Expected '==' conditional operator.\n");
        exit(1);
    }
    char op_str[3] = {currentToken.text[0], currentToken.text[1], '\0'};

    getNextToken(); // consume '=='
    
    ASTNode *right_expr = parseExpression();
    
    expect(TOKEN_RPAREN); // consume ')'

    ASTNode *condition = newASTNode(AST_BINARY_OP, op_str);
    condition->left = left_expr;
    condition->right = right_expr;
    
    return condition;
}

// Grammar: if_stmt -> if ( Conditional ) { StatementBlock }
ASTNode *parseIfStatement() {
    expect(TOKEN_IF); // consume 'if'
    
    ASTNode *condition = parseConditional();
    
    expect(TOKEN_LBRACE); // consume '{'
    
    ASTNode *body_start = NULL;
    ASTNode **current = &body_start;

    while (currentToken.type != TOKEN_RBRACE) {
        ASTNode *stmt = parseStatement();
        if (stmt) {
             *current = stmt;
             current = &stmt->next;
        } else {
            break;
        }
    }
    
    expect(TOKEN_RBRACE); // consume '}'

    ASTNode *if_node = newASTNode(AST_IF_STMT, NULL);
    if_node->condition = condition;
    if_node->body = body_start;
    
    return if_node;
}

// Grammar: statement -> declaration | assignment | if_stmt
ASTNode *parseStatement() {
    if (currentToken.type == TOKEN_INT) {
        return parseDeclaration();
    } else if (currentToken.type == TOKEN_IF) {
        return parseIfStatement();
    } else if (currentToken.type == TOKEN_IDENTIFIER) {
        return parseAssignment();
    } else {
        fprintf(stderr, "Syntax Error: Expected 'int', 'if', or identifier for start of statement, got '%s'\n", currentToken.text);
        exit(1);
    }
}

// Grammar: program -> { statement }
ASTNode *parseProgram() {
    // Initialize the lexer
    getNextToken(); 

    ASTNode *program = newASTNode(AST_PROGRAM, "Program");
    ASTNode **current_stmt_ptr = &program->left; // Start linking statements from program->left

    while (currentToken.type != TOKEN_EOF) {
        ASTNode *stmt = parseStatement();
        if (stmt) {
            *current_stmt_ptr = stmt;
            current_stmt_ptr = &stmt->next;
        }
    }
    
    return program;
}

// --- 3. CODE GENERATOR IMPLEMENTATION (Back-End) ---

char assemblyCode[MAX_CODE_SIZE];
int codeLen = 0;

// Utility to append assembly code (with formatting)
void emit(const char *format, ...) {
    char line[100];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);

    codeLen += snprintf(assemblyCode + codeLen, MAX_CODE_SIZE - codeLen, "%s\n", line);

    if (codeLen >= MAX_CODE_SIZE) {
        fprintf(stderr, "Error: Assembly code buffer overflow.\n");
        exit(1);
    }
}

// Function to generate a new unique label for jumps
int newLabel() {
    return nextLabel++;
}

// Generates code to evaluate an expression and leave the result in the Accumulator (A)
void generateExpression(ASTNode *node) {
    if (!node) return;

    if (node->type == AST_NUMBER) {
        // Immediate load: ldi A K
        emit("  ldi A %s", node->val); 
    } else if (node->type == AST_IDENTIFIER) {
        // Load from memory: lda %label
        emit("  lda %%%s ; Load %s into A", node->val, node->val);
    } else if (node->type == AST_BINARY_OP) {
        // --- Arithmetic operations (A = A op B) ---
        
        // 1. Evaluate Left Hand Side (LHS)
        generateExpression(node->left);
        
        // 2. Save LHS result in A to a temporary memory location
        emit("  sta %%%s ; Save LHS in %s", SCRATCHPAD_VAR, SCRATCHPAD_VAR); 
        
        // 3. Evaluate Right Hand Side (RHS)
        generateExpression(node->right);
        
        // 4. Move RHS result (currently in A) to Register B
        emit("  mov B A ; Move RHS to B");
        
        // 5. Load LHS result (from Temp1) back into Accumulator A
        emit("  lda %%%s ; Load LHS into A", SCRATCHPAD_VAR);
        
        // 6. Perform operation (A = A op B)
        if (strcmp(node->val, "+") == 0) {
            emit("  add ; A = A + B (LHS + RHS)");
        } else if (strcmp(node->val, "-") == 0) {
            emit("  sub ; A = A - B (LHS - RHS)");
        }
    }
}

// Generates code for a single statement
void generateStatement(ASTNode *node) {
    if (!node) return;

    switch (node->type) {
        case AST_DECLARATION:
            // Declarations only populate the symbol table.
            // The .data section is generated at the end.
            emit("; Variable declaration: int %s", node->val);
            break;

        case AST_ASSIGNMENT: {
            const char *varName = node->left->val;
            
            // 1. Generate code for the expression (result lands in A)
            generateExpression(node->right);

            // 2. Store A's result to the target variable's memory address
            emit("  sta %%%s ; Store A to %s", varName, varName);
            break;
        }

        case AST_IF_STMT: {
            int label_end = newLabel();
            
            // --- 1. Evaluate Condition (LHS - RHS) ---

            // A. Evaluate LHS (Result in A)
            generateExpression(node->condition->left);
            emit("  sta %%%s ; Save condition LHS in %s", SCRATCHPAD_VAR, SCRATCHPAD_VAR);

            // B. Evaluate RHS (Result in A)
            generateExpression(node->condition->right);
            emit("  mov B A ; Move RHS into B"); // B = RHS

            // C. Load LHS back into A
            emit("  lda %%%s ; Load LHS into A", SCRATCHPAD_VAR); // A = LHS

            // D. Perform Subtraction
            emit("  sub ; A = LHS - RHS. If zero, they are equal."); 
            
            // --- 2. Conditional Jump ---
            if (strcmp(node->condition->val, "==") == 0) {
                // jnz (Jump if Not Zero) means condition (LHS == RHS) is false.
                // --- FIX: Added '%%' to print a literal '%' for the jump label ---
                emit("  jnz %%L%d ; Jump to end if A != 0 (condition is false)", label_end);
            } else {
                fprintf(stderr, "Code Gen Error: Unsupported comparison operator '%s'.\n", node->condition->val);
                exit(1);
            }

            // --- 3. IF Body ---
            ASTNode *current = node->body;
            while (current) {
                generateStatement(current);
                current = current->next;
            }

            // --- 4. End Label ---
            // Label definition syntax (e.g., L0:) is correct.
            emit("L%d:", label_end);
            break;
        }
        
        default:
            fprintf(stderr, "Code Gen Error: Unknown AST node type %d\n", node->type);
            exit(1);
    }
}

// Main code generation function
void generateAssembly(ASTNode *program) {
    emit(".text");
    emit("");
    emit("; --- Generated 8-bit Assembly Code ---");
    emit("; Target CPU: lightcode/8bit-computer");
    emit("");
    
    emit("start:");

    ASTNode *current = program->left;
    while (current) {
        generateStatement(current);
        current = current->next;
    }

    emit("  hlt ; Program finished");

    // --- Add the .data section ---
    emit("");
    emit(".data");
    emit("");
    
    // Add our internal scratchpad variable
    emit("%s = 0 ; Internal scratchpad", SCRATCHPAD_VAR);

    // Add all user-declared variables from the symbol table
    for (int i = 0; i < symbolCount; i++) {
        emit("%s = 0 ; User variable", symbolTable[i].name);
    }
}


// --- MAIN FUNCTION ---

int main(int argc, char *argv[]) {
    if (argc != 3) {
        fprintf(stderr, "Usage: %s <input_simplelang_file> <output_assembly_file>\n", argv[0]);
        return 1;
    }

    // --- Phase 1: Lexing & Parsing (with Symbol Table creation) ---
    inputFile = fopen(argv[1], "r");
    if (!inputFile) {
        perror("Failed to open input file");
        return 1;
    }

    ASTNode *ast_root = parseProgram();
    fclose(inputFile);

    // --- Phase 2: Code Generation ---
    generateAssembly(ast_root);

    // --- Phase 3: Output Assembly File ---
    FILE *outputFile = fopen(argv[2], "w");
    if (!outputFile) {
        perror("Failed to open output file");
        return 1;
    }
    
    fprintf(outputFile, "%s", assemblyCode);
    fclose(outputFile);

    printf("Compilation successful!\n");
    printf("SimpleLang source: %s\n", argv[1]);
    printf("8-bit Assembly output: %s\n", argv[2]);

    return 0;
}