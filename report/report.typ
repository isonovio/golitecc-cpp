#set page(columns: 2)

= Golitecc compiler implemented in C++
*Yinong Wang*

This project is an adaptation of a compiler for Golite (a subset of Go) that I developed in Go last quarter in the Compilers class.

C++ has a far more expressive type system than Go.
The main purpose of this rewrite is to explore how C++'s type system helps enforce compile-time satefy.

== Architecture
- compiler program
  - parse out CLI arguments
  - call compiler passes on the source file
- repls
  - Golite semantics
    - lexemes
    - AST
    - symbol table
    - typing
    - operators
  - LLVM IR semantics
    - instructions
    - functions
    - programs
    - typing
    - values
  - ARM64 Assembly semantics
    - instructions
    - functions
    - programs
    - values
- compiler passes
  - front-end
    - lexing
    - parsing
    - semantic analysis
      - symbol registration
      - name reference checking
      - type checking
      - type resolution
      - control pass checking
    - ir
      - lowering
      - to-ssa
      - optimizaiton
  - back-end
    - code gen
      - out of ssa
      - liveness analysis
      - register allocation
      - assembly generation

== Design

=== Visitors
The compiler program includes 1) a set of representations such as AST nodes or LLVM IR instructions and 2) a set of passes on these representations such as formatting an AST node or converting an LLVM IR instruction to ARM64 Assembly instructions.

The compiler program can be viewed as comprised of a table of mini-routines cross-indexed by the representation they work on and the pass they implement.

In the original Go implementation, methods on types must live in the same module where the type is defined, which leaves use with two unideal solutions.
- define the subroutines in the same module as the representation, which is bad for modularization, as the representation should not need to know which passes will be applied to it.
- use runtime type assertions to determine which subroutine to use, which is bad for type satefy.

In C++, we can use the visitor pattern to solve this problem.
The types that we provide visitor for must be members of a variant, which is safer than open type-swithcing in Go
We can also define the visitors together at the place where a pass uses it, which is ideal for modularization.

=== Type Tags
In the original Go program, many fields of an representation are initialized with a `nil` pointer and then later filled with information as the compiler analysis proceeds.
For example, all AST nodes have a field called `ty` which starts with a `nil` pointer and will be filled with type information after type resolution.
This is bad for type safety because I might accidentlly access this field before it is resolved.
It is also bad for modularization, as in the example above, the AST node should not need to know about its type.

==== AST Nodes
In my C++ implementation, I designed a collection called `NodeArena` where AST nodes are stored in a vector and indexed by an unsigned integer, called `NodeId`.
The AST nodes hold reference to their child nodes through `NodeId`s.

This decouples AST nodes from its metadata, because information like the source location of an AST node, or its resolved types will be stored in a separate data structure indexed by the same `NodeId`s, so that the AST nodes themselves don't hold need to know about the compiler passes that generate this information.

Moreover, `NodeId` is designed to be a class template that holds a tag type that tags which kind of AST nodes it points to.
First, all AST node types are tags which tags themselves, like `NodeId<BinaryExpr>` is a `NodeId` that points to a `BinaryExpr` node.
Moreover, we defined a set of union types on the AST nodes, such as `LVal`, `Expr`, and `Stmt`.
Then we can use `NodeId<tag::Expr>` to indicate that the `NodeId` points to a node that is an expression node, even though we don't know which concrete type it is.
This avoids the need to all runtime type assertions as `NodeId`s are always tagged with maximum available information at its call site.

==== Compiler Phases
`Compiler` is a class template that is specialized for different `Phase`s.
Each `Compiler<Phase>` inherits from its previous phase.
This guarantees that the entire representation has no `NULL` pointers or `nullopt`s, and a phase only has access to information provided by the previous phase.
After running a compiler pass, the new `Compiler<Phase>` is filled with new information produced by the current pass.

==== Semantic Analysis Paases and the Symbol Table
Similarly, the symbol table is also specialized for `Table<sema::Phase::Name>` and `Table<sema::Phase::Type>` because it is built in two passes, the first one registers the identifies and the second one registers type information

=== Custom Collections
Many parts of the compiler needs a data structure that provides $O(1)$ lookup and iteration on insertion order.
I created a collection classed called `indexe_map` that provides the aforementioned interface using a `deque` and an `unordered_map`.
The encapsulation enforces reference validity when the map is updated.


== LLM Use Disclosure
I used Claude Oput 4.6 to
- write the formatters of representations.
- fill in the arms of a visitor.

`style.md` specifies my personal code style preference.
I instructed the LLM to follow it when generating code.

== Example
=== Source Code
```go
type vec2 struct {
    x int;
    y int;
};

type twoVecs struct {
    x *vec2;
    y *vec2;
};

var globalSc int;

func add1(a int) int {
    return a + 1;
}

func sum(v *vec2) int {
    return v.x + v.y;
}

func main() {
    var a int;
    var b int;
    var v *vec2;

    v = new vec2;
    v.x = 1;
    v.y = v.x * 10;
    printf("%d\n", sum(v));

    a = 42;
    if (a < 100) {
        a = add1(a);
    }
    printf("%d\n", a);

    for (a > 24 || a < 16) {
        if (a >= 10) {
            b = a - 20 - 4;
            a = -b + 20;
        } else {
            b = 20 - a - 4;
            a = b + 20;
        }
        printf("%d\n", a);
    }
    delete v;
}
```
=== Lexeme Stream
```
< 1,  1> type
< 1,  6> ID(vec2)
< 1, 11> struct
< 1, 18> {
< 2,  5> ID(x)
< 2,  7> int
< 2, 10> ;
< 3,  5> ID(y)
< 3,  7> int
< 3, 10> ;
< 4,  1> }
< 4,  2> ;
< 6,  1> type
< 6,  6> ID(twoVecs)
< 6, 14> struct
< 6, 21> {
< 7,  5> ID(x)
< 7,  7> *
< 7,  8> ID(vec2)
< 7, 12> ;
< 8,  5> ID(y)
< 8,  7> *
< 8,  8> ID(vec2)
< 8, 12> ;
< 9,  1> }
< 9,  2> ;
<11,  1> var
<11,  5> ID(globalSc)
<11, 14> int
<11, 17> ;
<13,  1> func
<13,  6> ID(add1)
<13, 10> (
<13, 11> ID(a)
<13, 13> int
<13, 16> )
<13, 18> int
<13, 22> {
<14,  5> return
<14, 12> ID(a)
<14, 14> +
<14, 16> INT(1)
<14, 17> ;
<15,  1> }
<17,  1> func
<17,  6> ID(sum)
<17,  9> (
<17, 10> ID(v)
<17, 12> *
<17, 13> ID(vec2)
<17, 17> )
<17, 19> int
<17, 23> {
<18,  5> return
<18, 12> ID(v)
<18, 13> .
<18, 14> ID(x)
<18, 16> +
<18, 18> ID(v)
<18, 19> .
<18, 20> ID(y)
<18, 21> ;
<19,  1> }
<21,  1> func
<21,  6> ID(main)
<21, 10> (
<21, 11> )
<21, 13> {
<22,  5> var
<22,  9> ID(a)
<22, 11> int
<22, 14> ;
<23,  5> var
<23,  9> ID(b)
<23, 11> int
<23, 14> ;
<24,  5> var
<24,  9> ID(v)
<24, 11> *
<24, 12> ID(vec2)
<24, 16> ;
<26,  5> ID(v)
<26,  7> =
<26,  9> new
<26, 13> ID(vec2)
<26, 17> ;
<27,  5> ID(v)
<27,  6> .
<27,  7> ID(x)
<27,  9> =
<27, 11> INT(1)
<27, 12> ;
<28,  5> ID(v)
<28,  6> .
<28,  7> ID(y)
<28,  9> =
<28, 11> ID(v)
<28, 12> .
<28, 13> ID(x)
<28, 15> *
<28, 17> INT(10)
<28, 19> ;
<29,  5> printf
<29, 11> (
<29, 12> STR("%d\n")
<29, 18> ,
<29, 20> ID(sum)
<29, 23> (
<29, 24> ID(v)
<29, 25> )
<29, 26> )
<29, 27> ;
<31,  5> ID(a)
<31,  7> =
<31,  9> INT(42)
<31, 11> ;
<32,  5> if
<32,  8> (
<32,  9> ID(a)
<32, 11> <
<32, 13> INT(100)
<32, 16> )
<32, 18> {
<33,  9> ID(a)
<33, 11> =
<33, 13> ID(add1)
<33, 17> (
<33, 18> ID(a)
<33, 19> )
<33, 20> ;
<34,  5> }
<35,  5> printf
<35, 11> (
<35, 12> STR("%d\n")
<35, 18> ,
<35, 20> ID(a)
<35, 21> )
<35, 22> ;
<37,  5> for
<37,  9> (
<37, 10> ID(a)
<37, 12> >
<37, 14> INT(24)
<37, 17> ||
<37, 20> ID(a)
<37, 22> <
<37, 24> INT(16)
<37, 26> )
<37, 28> {
<38,  9> if
<38, 12> (
<38, 13> ID(a)
<38, 15> >=
<38, 18> INT(10)
<38, 20> )
<38, 22> {
<39, 13> ID(b)
<39, 15> =
<39, 17> ID(a)
<39, 19> -
<39, 21> INT(20)
<39, 24> -
<39, 26> INT(4)
<39, 27> ;
<40, 13> ID(a)
<40, 15> =
<40, 17> -
<40, 18> ID(b)
<40, 20> +
<40, 22> INT(20)
<40, 24> ;
<41,  9> }
<41, 11> else
<41, 16> {
<42, 13> ID(b)
<42, 15> =
<42, 17> INT(20)
<42, 20> -
<42, 22> ID(a)
<42, 24> -
<42, 26> INT(4)
<42, 27> ;
<43, 13> ID(a)
<43, 15> =
<43, 17> ID(b)
<43, 19> +
<43, 21> INT(20)
<43, 23> ;
<44,  9> }
<45,  9> printf
<45, 15> (
<45, 16> STR("%d\n")
<45, 22> ,
<45, 24> ID(a)
<45, 25> )
<45, 26> ;
<46,  5> }
<47,  5> delete
<47, 12> ID(v)
<47, 13> ;
<48,  1> }
<49,  1> EOF
```
=== AST
```
Program
    TypeDef vec2
        FieldDecl x int
        FieldDecl y int
    TypeDef twoVecs
        FieldDecl x *vec2
        FieldDecl y *vec2
    VarDecl globalSc int
    FuncDef add1 -> int
        FieldDecl a int
        ReturnStmt
            BinaryExpr +
                VarExpr a
                IntLit 1
    FuncDef sum -> int
        FieldDecl v *vec2
        ReturnStmt
            BinaryExpr +
                FieldExpr .x
                    VarExpr v
                FieldExpr .y
                    VarExpr v
    FuncDef main -> void
        VarDecl a int
        VarDecl b int
        VarDecl v *vec2
        AssignStmt
            VarExpr v
            NewExpr vec2
        AssignStmt
            FieldExpr .x
                VarExpr v
            IntLit 1
        AssignStmt
            FieldExpr .y
                VarExpr v
            BinaryExpr *
                FieldExpr .x
                    VarExpr v
                IntLit 10
        PrintStmt "%d\n"
            InvocExpr sum
                VarExpr v
        AssignStmt
            VarExpr a
            IntLit 42
        CondStmt
            BinaryExpr <
                VarExpr a
                IntLit 100
            then
            AssignStmt
                VarExpr a
                InvocExpr add1
                    VarExpr a
        PrintStmt "%d\n"
            VarExpr a
        LoopStmt
            BinaryExpr ||
                BinaryExpr >
                    VarExpr a
                    IntLit 24
                BinaryExpr <
                    VarExpr a
                    IntLit 16
            CondStmt
                BinaryExpr >=
                    VarExpr a
                    IntLit 10
                then
                AssignStmt
                    VarExpr b
                    BinaryExpr -
                        BinaryExpr -
                            VarExpr a
                            IntLit 20
                        IntLit 4
                AssignStmt
                    VarExpr a
                    BinaryExpr +
                        UnaryExpr -
                            VarExpr b
                        IntLit 20
                else
                AssignStmt
                    VarExpr b
                    BinaryExpr -
                        BinaryExpr -
                            IntLit 20
                            VarExpr a
                        IntLit 4
                AssignStmt
                    VarExpr a
                    BinaryExpr +
                        VarExpr b
                        IntLit 20
            PrintStmt "%d\n"
                VarExpr a
        DeleteStmt
            VarExpr v
```
=== Symbol Table
```
=== Global Variables ===
var globalSc int

=== Types ===
type vec2 struct {x int, y int}
type twoVecs struct {x *vec2, y *vec2}

=== Functions ===
func add1(a int) int
    var a int
func sum(v *vec2) int
    var v *vec2
func main()
    var a int
    var b int
    var v *vec2
```
=== Target: Stack-based LLVM
```llvm
; Auto-Generated LLVM IR

source_filename = "minimal.golite"
target triple = ""

; Type Definitions
%struct_vec2 = type { i64, i64 }
%struct_twoVecs = type { %struct_vec2*, %struct_vec2* }

; Global Variables
@_scan = common global i64 0
@globalSc = common global i64 0

; Static Strings
@_str_0 = private unnamed_addr constant [4 x i8] c"%ld\00"
@_str_1 = private unnamed_addr constant [5 x i8] c"%ld\0A\00"
@_str_2 = private unnamed_addr constant [5 x i8] c"%ld\0A\00"
@_str_3 = private unnamed_addr constant [5 x i8] c"%ld\0A\00"

; Function Definitions
define i64 @add1(i64 %_a) {
  L0:
    %a = alloca i64
    store i64 %_a, i64* %a
    %_r1 = load i64, i64* %a
    %_r2 = add i64 %_r1, 1
    ret i64 %_r2
}
define i64 @sum(%struct_vec2* %_v) {
  L0:
    %v = alloca %struct_vec2*
    store %struct_vec2* %_v, %struct_vec2** %v
    %_r1 = load %struct_vec2*, %struct_vec2** %v
    %_r2 = getelementptr %struct_vec2, %struct_vec2* %_r1, i32 0, i32 0
    %_r3 = load i64, i64* %_r2
    %_r4 = load %struct_vec2*, %struct_vec2** %v
    %_r5 = getelementptr %struct_vec2, %struct_vec2* %_r4, i32 0, i32 1
    %_r6 = load i64, i64* %_r5
    %_r7 = add i64 %_r3, %_r6
    ret i64 %_r7
}
define i64 @main() {
  L0:
    %a = alloca i64
    %b = alloca i64
    %v = alloca %struct_vec2*
    %_r1 = call i8* (i32) @malloc(i32 16)
    %_r2 = bitcast i8* %_r1 to %struct_vec2*
    store %struct_vec2* %_r2, %struct_vec2** %v
    %_r3 = load %struct_vec2*, %struct_vec2** %v
    %_r4 = getelementptr %struct_vec2, %struct_vec2* %_r3, i32 0, i32 0
    store i64 1, i64* %_r4
    %_r5 = load %struct_vec2*, %struct_vec2** %v
    %_r6 = getelementptr %struct_vec2, %struct_vec2* %_r5, i32 0, i32 1
    %_r7 = load %struct_vec2*, %struct_vec2** %v
    %_r8 = getelementptr %struct_vec2, %struct_vec2* %_r7, i32 0, i32 0
    %_r9 = load i64, i64* %_r8
    %_r10 = mul i64 %_r9, 10
    store i64 %_r10, i64* %_r6
    %_r11 = getelementptr [5 x i8], [5 x i8]* @_str_1, i32 0, i32 0
    %_r12 = load %struct_vec2*, %struct_vec2** %v
    %_r13 = call i64 (%struct_vec2*) @sum(%struct_vec2* %_r12)
    call i32 (i8*, ...) @printf(i8* %_r11, i64 %_r13)
    store i64 42, i64* %a
    %_r14 = load i64, i64* %a
    %_r15 = icmp slt i64 %_r14, 100
    br i1 %_r15, label %L1, label %L2
  L1:
    %_r16 = load i64, i64* %a
    %_r17 = call i64 (i64) @add1(i64 %_r16)
    store i64 %_r17, i64* %a
    br label %L3
  L2:
    br label %L3
  L3:
    %_r18 = getelementptr [5 x i8], [5 x i8]* @_str_2, i32 0, i32 0
    %_r19 = load i64, i64* %a
    call i32 (i8*, ...) @printf(i8* %_r18, i64 %_r19)
    br label %L4
  L4:
    %_r20 = load i64, i64* %a
    %_r21 = icmp sgt i64 %_r20, 24
    %_r22 = load i64, i64* %a
    %_r23 = icmp slt i64 %_r22, 16
    %_r24 = or i1 %_r21, %_r23
    br i1 %_r24, label %L5, label %L6
  L5:
    %_r25 = load i64, i64* %a
    %_r26 = icmp sge i64 %_r25, 10
    br i1 %_r26, label %L7, label %L8
  L6:
    %_r40 = load %struct_vec2*, %struct_vec2** %v
    %_r41 = bitcast %struct_vec2* %_r40 to i8*
    call void (i8*) @free(i8* %_r41)
    ret i64 0
  L7:
    %_r27 = load i64, i64* %a
    %_r28 = sub i64 %_r27, 20
    %_r29 = sub i64 %_r28, 4
    store i64 %_r29, i64* %b
    %_r30 = load i64, i64* %b
    %_r31 = sub i64 0, %_r30
    %_r32 = add i64 %_r31, 20
    store i64 %_r32, i64* %a
    br label %L9
  L8:
    %_r33 = load i64, i64* %a
    %_r34 = sub i64 20, %_r33
    %_r35 = sub i64 %_r34, 4
    store i64 %_r35, i64* %b
    %_r36 = load i64, i64* %b
    %_r37 = add i64 %_r36, 20
    store i64 %_r37, i64* %a
    br label %L9
  L9:
    %_r38 = getelementptr [5 x i8], [5 x i8]* @_str_3, i32 0, i32 0
    %_r39 = load i64, i64* %a
    call i32 (i8*, ...) @printf(i8* %_r38, i64 %_r39)
    br label %L4
}

; Function Declarations
declare i8* @malloc(i32)
declare void @free(i8*)
declare i32 @printf(i8*, ...)
declare i32 @scanf(i8*, ...)
```
=== Target: Register-based LLVM
```llvm
; Auto-Generated LLVM IR

source_filename = "minimal.golite"
target triple = ""

; Type Definitions
%struct_vec2 = type { i64, i64 }
%struct_twoVecs = type { %struct_vec2*, %struct_vec2* }

; Global Variables
@_scan = common global i64 0
@globalSc = common global i64 0

; Static Strings
@_str_0 = private unnamed_addr constant [4 x i8] c"%ld\00"
@_str_1 = private unnamed_addr constant [5 x i8] c"%ld\0A\00"
@_str_2 = private unnamed_addr constant [5 x i8] c"%ld\0A\00"
@_str_3 = private unnamed_addr constant [5 x i8] c"%ld\0A\00"

; Function Definitions
define i64 @add1(i64 %_a) {
  L0:
    %_r2 = add i64 %_a, 1
    ret i64 %_r2
}
define i64 @sum(%struct_vec2* %_v) {
  L0:
    %_r2 = getelementptr %struct_vec2, %struct_vec2* %_v, i32 0, i32 0
    %_r3 = load i64, i64* %_r2
    %_r5 = getelementptr %struct_vec2, %struct_vec2* %_v, i32 0, i32 1
    %_r6 = load i64, i64* %_r5
    %_r7 = add i64 %_r3, %_r6
    ret i64 %_r7
}
define i64 @main() {
  L0:
    %_r1 = call i8* (i32) @malloc(i32 16)
    %_r2 = bitcast i8* %_r1 to %struct_vec2*
    %_r4 = getelementptr %struct_vec2, %struct_vec2* %_r2, i32 0, i32 0
    store i64 1, i64* %_r4
    %_r6 = getelementptr %struct_vec2, %struct_vec2* %_r2, i32 0, i32 1
    %_r8 = getelementptr %struct_vec2, %struct_vec2* %_r2, i32 0, i32 0
    %_r9 = load i64, i64* %_r8
    %_r10 = mul i64 %_r9, 10
    store i64 %_r10, i64* %_r6
    %_r11 = getelementptr [5 x i8], [5 x i8]* @_str_1, i32 0, i32 0
    %_r13 = call i64 (%struct_vec2*) @sum(%struct_vec2* %_r2)
    call i32 (i8*, ...) @printf(i8* %_r11, i64 %_r13)
    %_r15 = icmp slt i64 42, 100
    br i1 %_r15, label %L1, label %L2
  L1:
    %_r17 = call i64 (i64) @add1(i64 42)
    br label %L3
  L2:
    br label %L3
  L3:
    %_r42 = phi i64 [%_r17, %L1], [42, %L2]
    %_r18 = getelementptr [5 x i8], [5 x i8]* @_str_2, i32 0, i32 0
    call i32 (i8*, ...) @printf(i8* %_r18, i64 %_r42)
    br label %L4
  L4:
    %_r46 = phi i64 [0, %L3], [%_r43, %L9]
    %_r45 = phi i64 [%_r42, %L3], [%_r44, %L9]
    %_r21 = icmp sgt i64 %_r45, 24
    %_r23 = icmp slt i64 %_r45, 16
    %_r24 = or i1 %_r21, %_r23
    br i1 %_r24, label %L5, label %L6
  L5:
    %_r26 = icmp sge i64 %_r45, 10
    br i1 %_r26, label %L7, label %L8
  L7:
    %_r28 = sub i64 %_r45, 20
    %_r29 = sub i64 %_r28, 4
    %_r31 = sub i64 0, %_r29
    %_r32 = add i64 %_r31, 20
    br label %L9
  L8:
    %_r34 = sub i64 20, %_r45
    %_r35 = sub i64 %_r34, 4
    %_r37 = add i64 %_r35, 20
    br label %L9
  L9:
    %_r44 = phi i64 [%_r32, %L7], [%_r37, %L8]
    %_r43 = phi i64 [%_r29, %L7], [%_r35, %L8]
    %_r38 = getelementptr [5 x i8], [5 x i8]* @_str_3, i32 0, i32 0
    call i32 (i8*, ...) @printf(i8* %_r38, i64 %_r44)
    br label %L4
  L6:
    %_r41 = bitcast %struct_vec2* %_r2 to i8*
    call void (i8*) @free(i8* %_r41)
    ret i64 0
}

; Function Declarations
declare i8* @malloc(i32)
declare void @free(i8*)
declare i32 @printf(i8*, ...)
declare i32 @scanf(i8*, ...)
```
=== Target: ARM64 Assembly
```asm
.arch armv8-a

// Global Variables:
.comm _scan, 8, 8
.comm globalSc, 8, 8

// Static Strings:
._str_0:
		.asciz "%ld"
		.size "._str_0", 4

._str_1:
		.asciz "%ld\n"
		.size "._str_1", 5

._str_2:
		.asciz "%ld\n"
		.size "._str_2", 5

._str_3:
		.asciz "%ld\n"
		.size "._str_3", 5


// Functions:
		.text

		.type add1, %function
		.global add1
		.p2align 2
add1:
	.Lentry_add1:
		sub sp, sp, #16
		str x29, [sp]
		str x30, [sp, #8]
		mov x29, sp
		mov x0, x0
	.L0_add1:
		// %_r2 = add i64 %_a, 1
		add x1, x0, #1
		// ret i64 %_r2
		mov x0, x1
		b .Lexit_add1
	.Lexit_add1:
		ldr x29, [sp]
		ldr x30, [sp, #8]
		add sp, sp, #16
		ret
	.size add1, (. - add1)


		.type sum, %function
		.global sum
		.p2align 2
sum:
	.Lentry_sum:
		sub sp, sp, #16
		str x29, [sp]
		str x30, [sp, #8]
		mov x29, sp
		mov x0, x0
	.L0_sum:
		// %_r2 = getelementptr %struct_vec2, %struct_vec2* %_v, i32 0, i32 0
		mov x1, x0
		// %_r3 = load i64, i64* %_r2
		ldr x2, [x1]
		// %_r5 = getelementptr %struct_vec2, %struct_vec2* %_v, i32 0, i32 1
		add x3, x0, #8
		// %_r6 = load i64, i64* %_r5
		ldr x4, [x3]
		// %_r7 = add i64 %_r3, %_r6
		add x5, x2, x4
		// ret i64 %_r7
		mov x0, x5
		b .Lexit_sum
	.Lexit_sum:
		ldr x29, [sp]
		ldr x30, [sp, #8]
		add sp, sp, #16
		ret
	.size sum, (. - sum)


		.type main, %function
		.global main
		.p2align 2
main:
	.Lentry_main:
		sub sp, sp, #96
		str x29, [sp]
		str x30, [sp, #8]
		mov x29, sp
		str x19, [sp, #16]
		str x20, [sp, #24]
		str x21, [sp, #32]
		str x22, [sp, #40]
		str x23, [sp, #48]
		str x24, [sp, #56]
		str x25, [sp, #64]
		str x26, [sp, #72]
		str x27, [sp, #80]
		str x28, [sp, #88]
	.L0_main:
		// %_r1 = call i8* (i32) @malloc(i32 16)
		sub sp, sp, #128
		str x0, [sp]
		str x1, [sp, #8]
		str x2, [sp, #16]
		str x3, [sp, #24]
		str x4, [sp, #32]
		str x5, [sp, #40]
		str x6, [sp, #48]
		str x7, [sp, #56]
		str x9, [sp, #64]
		str x10, [sp, #72]
		str x11, [sp, #80]
		str x12, [sp, #88]
		str x13, [sp, #96]
		str x14, [sp, #104]
		str x15, [sp, #112]
		bl malloc
		mov x17, x0
		ldr x0, [sp]
		ldr x1, [sp, #8]
		ldr x2, [sp, #16]
		ldr x3, [sp, #24]
		ldr x4, [sp, #32]
		ldr x5, [sp, #40]
		ldr x6, [sp, #48]
		ldr x7, [sp, #56]
		ldr x9, [sp, #64]
		ldr x10, [sp, #72]
		ldr x11, [sp, #80]
		ldr x12, [sp, #88]
		ldr x13, [sp, #96]
		ldr x14, [sp, #104]
		ldr x15, [sp, #112]
		add sp, sp, #128
		mov x0, x17
		// %_r2 = bitcast i8* %_r1 to %struct_vec2*
		mov x1, x0
		// %_r4 = getelementptr %struct_vec2, %struct_vec2* %_r2, i32 0, i32 0
		mov x2, x1
		// store i64 1, i64* %_r4
		mov x16, #1
		str x16, [x2]
		// %_r6 = getelementptr %struct_vec2, %struct_vec2* %_r2, i32 0, i32 1
		add x3, x1, #8
		// %_r8 = getelementptr %struct_vec2, %struct_vec2* %_r2, i32 0, i32 0
		mov x4, x1
		// %_r9 = load i64, i64* %_r8
		ldr x5, [x4]
		// %_r10 = mul i64 %_r9, 10
		mov x17, #10
		mul x6, x5, x17
		// store i64 %_r10, i64* %_r6
		str x6, [x3]
		// %_r11 = getelementptr [5 x i8], [5 x i8]* @_str_1, i32 0, i32 0
		adrp x7, ._str_1
		add x7, x7, :lo12:._str_1
		// %_r13 = call i64 (%struct_vec2*) @sum(%struct_vec2* %_r2)
		sub sp, sp, #128
		str x0, [sp]
		str x1, [sp, #8]
		str x2, [sp, #16]
		str x3, [sp, #24]
		str x4, [sp, #32]
		str x5, [sp, #40]
		str x6, [sp, #48]
		str x7, [sp, #56]
		str x9, [sp, #64]
		str x10, [sp, #72]
		str x11, [sp, #80]
		str x12, [sp, #88]
		str x13, [sp, #96]
		str x14, [sp, #104]
		str x15, [sp, #112]
		mov x0, x1
		bl sum
		mov x17, x0
		ldr x0, [sp]
		ldr x1, [sp, #8]
		ldr x2, [sp, #16]
		ldr x3, [sp, #24]
		ldr x4, [sp, #32]
		ldr x5, [sp, #40]
		ldr x6, [sp, #48]
		ldr x7, [sp, #56]
		ldr x9, [sp, #64]
		ldr x10, [sp, #72]
		ldr x11, [sp, #80]
		ldr x12, [sp, #88]
		ldr x13, [sp, #96]
		ldr x14, [sp, #104]
		ldr x15, [sp, #112]
		add sp, sp, #128
		mov x9, x17
		// call i32 (i8*, ...) @printf(i8* %_r11, i64 %_r13)
		sub sp, sp, #128
		str x0, [sp]
		str x1, [sp, #8]
		str x2, [sp, #16]
		str x3, [sp, #24]
		str x4, [sp, #32]
		str x5, [sp, #40]
		str x6, [sp, #48]
		str x7, [sp, #56]
		str x9, [sp, #64]
		str x10, [sp, #72]
		str x11, [sp, #80]
		str x12, [sp, #88]
		str x13, [sp, #96]
		str x14, [sp, #104]
		str x15, [sp, #112]
		mov x0, x7
		mov x1, x9
		bl printf
		mov x17, x0
		ldr x0, [sp]
		ldr x1, [sp, #8]
		ldr x2, [sp, #16]
		ldr x3, [sp, #24]
		ldr x4, [sp, #32]
		ldr x5, [sp, #40]
		ldr x6, [sp, #48]
		ldr x7, [sp, #56]
		ldr x9, [sp, #64]
		ldr x10, [sp, #72]
		ldr x11, [sp, #80]
		ldr x12, [sp, #88]
		ldr x13, [sp, #96]
		ldr x14, [sp, #104]
		ldr x15, [sp, #112]
		add sp, sp, #128
		mov x16, x17
		// %_r15 = icmp slt i64 42, 100
		mov x10, #42
		cmp x10, #100
		cset x10, lt
		// br i1 %_r15, label %L1, label %L2
		cbnz x10, .L1_main
		b .L2_main
	.L1_main:
		// %_r17 = call i64 (i64) @add1(i64 42)
		sub sp, sp, #128
		str x0, [sp]
		str x1, [sp, #8]
		str x2, [sp, #16]
		str x3, [sp, #24]
		str x4, [sp, #32]
		str x5, [sp, #40]
		str x6, [sp, #48]
		str x7, [sp, #56]
		str x9, [sp, #64]
		str x10, [sp, #72]
		str x11, [sp, #80]
		str x12, [sp, #88]
		str x13, [sp, #96]
		str x14, [sp, #104]
		str x15, [sp, #112]
		bl add1
		mov x17, x0
		ldr x0, [sp]
		ldr x1, [sp, #8]
		ldr x2, [sp, #16]
		ldr x3, [sp, #24]
		ldr x4, [sp, #32]
		ldr x5, [sp, #40]
		ldr x6, [sp, #48]
		ldr x7, [sp, #56]
		ldr x9, [sp, #64]
		ldr x10, [sp, #72]
		ldr x11, [sp, #80]
		ldr x12, [sp, #88]
		ldr x13, [sp, #96]
		ldr x14, [sp, #104]
		ldr x15, [sp, #112]
		add sp, sp, #128
		mov x11, x17
		// [PSEUDO] %_r42 = i64 %_r17
		mov x12, x11
		// br label %L3
		b .L3_main
	.L2_main:
		// [PSEUDO] %_r42 = i64 42
		// br label %L3
		b .L3_main
	.L3_main:
		// %_r18 = getelementptr [5 x i8], [5 x i8]* @_str_2, i32 0, i32 0
		adrp x13, ._str_2
		add x13, x13, :lo12:._str_2
		// call i32 (i8*, ...) @printf(i8* %_r18, i64 %_r42)
		sub sp, sp, #128
		str x0, [sp]
		str x1, [sp, #8]
		str x2, [sp, #16]
		str x3, [sp, #24]
		str x4, [sp, #32]
		str x5, [sp, #40]
		str x6, [sp, #48]
		str x7, [sp, #56]
		str x9, [sp, #64]
		str x10, [sp, #72]
		str x11, [sp, #80]
		str x12, [sp, #88]
		str x13, [sp, #96]
		str x14, [sp, #104]
		str x15, [sp, #112]
		mov x0, x13
		mov x1, x12
		bl printf
		mov x17, x0
		ldr x0, [sp]
		ldr x1, [sp, #8]
		ldr x2, [sp, #16]
		ldr x3, [sp, #24]
		ldr x4, [sp, #32]
		ldr x5, [sp, #40]
		ldr x6, [sp, #48]
		ldr x7, [sp, #56]
		ldr x9, [sp, #64]
		ldr x10, [sp, #72]
		ldr x11, [sp, #80]
		ldr x12, [sp, #88]
		ldr x13, [sp, #96]
		ldr x14, [sp, #104]
		ldr x15, [sp, #112]
		add sp, sp, #128
		mov x16, x17
		// [PSEUDO] %_r46 = i64 0
		// [PSEUDO] %_r45 = i64 %_r42
		mov x15, x12
		// br label %L4
		b .L4_main
	.L4_main:
		// %_r21 = icmp sgt i64 %_r45, 24
		cmp x15, #24
		cset x19, gt
		// %_r23 = icmp slt i64 %_r45, 16
		cmp x15, #16
		cset x20, lt
		// %_r24 = or i1 %_r21, %_r23
		orr x21, x19, x20
		// br i1 %_r24, label %L5, label %L6
		cbnz x21, .L5_main
		b .L6_main
	.L5_main:
		// %_r26 = icmp sge i64 %_r45, 10
		cmp x15, #10
		cset x22, ge
		// br i1 %_r26, label %L7, label %L8
		cbnz x22, .L7_main
		b .L8_main
	.L7_main:
		// %_r28 = sub i64 %_r45, 20
		sub x23, x15, #20
		// %_r29 = sub i64 %_r28, 4
		sub x24, x23, #4
		// %_r31 = sub i64 0, %_r29
		mov x25, #0
		sub x25, x25, x24
		// %_r32 = add i64 %_r31, 20
		add x26, x25, #20
		// [PSEUDO] %_r44 = i64 %_r32
		mov x27, x26
		// [PSEUDO] %_r43 = i64 %_r29
		mov x28, x24
		// br label %L9
		b .L9_main
	.L8_main:
		// %_r34 = sub i64 20, %_r45
		mov x0, #20
		sub x0, x0, x15
		// %_r35 = sub i64 %_r34, 4
		sub x2, x0, #4
		// %_r37 = add i64 %_r35, 20
		add x4, x2, #20
		// [PSEUDO] %_r44 = i64 %_r37
		mov x27, x4
		// [PSEUDO] %_r43 = i64 %_r35
		mov x28, x2
		// br label %L9
		b .L9_main
	.L9_main:
		// %_r38 = getelementptr [5 x i8], [5 x i8]* @_str_3, i32 0, i32 0
		adrp x5, ._str_3
		add x5, x5, :lo12:._str_3
		// call i32 (i8*, ...) @printf(i8* %_r38, i64 %_r44)
		sub sp, sp, #128
		str x0, [sp]
		str x1, [sp, #8]
		str x2, [sp, #16]
		str x3, [sp, #24]
		str x4, [sp, #32]
		str x5, [sp, #40]
		str x6, [sp, #48]
		str x7, [sp, #56]
		str x9, [sp, #64]
		str x10, [sp, #72]
		str x11, [sp, #80]
		str x12, [sp, #88]
		str x13, [sp, #96]
		str x14, [sp, #104]
		str x15, [sp, #112]
		mov x0, x5
		mov x1, x27
		bl printf
		mov x17, x0
		ldr x0, [sp]
		ldr x1, [sp, #8]
		ldr x2, [sp, #16]
		ldr x3, [sp, #24]
		ldr x4, [sp, #32]
		ldr x5, [sp, #40]
		ldr x6, [sp, #48]
		ldr x7, [sp, #56]
		ldr x9, [sp, #64]
		ldr x10, [sp, #72]
		ldr x11, [sp, #80]
		ldr x12, [sp, #88]
		ldr x13, [sp, #96]
		ldr x14, [sp, #104]
		ldr x15, [sp, #112]
		add sp, sp, #128
		mov x16, x17
		// [PSEUDO] %_r46 = i64 %_r43
		mov x14, x28
		// [PSEUDO] %_r45 = i64 %_r44
		mov x15, x27
		// br label %L4
		b .L4_main
	.L6_main:
		// %_r41 = bitcast %struct_vec2* %_r2 to i8*
		mov x6, x1
		// call void (i8*) @free(i8* %_r41)
		sub sp, sp, #128
		str x0, [sp]
		str x1, [sp, #8]
		str x2, [sp, #16]
		str x3, [sp, #24]
		str x4, [sp, #32]
		str x5, [sp, #40]
		str x6, [sp, #48]
		str x7, [sp, #56]
		str x9, [sp, #64]
		str x10, [sp, #72]
		str x11, [sp, #80]
		str x12, [sp, #88]
		str x13, [sp, #96]
		str x14, [sp, #104]
		str x15, [sp, #112]
		mov x0, x6
		bl free
		ldr x0, [sp]
		ldr x1, [sp, #8]
		ldr x2, [sp, #16]
		ldr x3, [sp, #24]
		ldr x4, [sp, #32]
		ldr x5, [sp, #40]
		ldr x6, [sp, #48]
		ldr x7, [sp, #56]
		ldr x9, [sp, #64]
		ldr x10, [sp, #72]
		ldr x11, [sp, #80]
		ldr x12, [sp, #88]
		ldr x13, [sp, #96]
		ldr x14, [sp, #104]
		ldr x15, [sp, #112]
		add sp, sp, #128
		// ret i64 0
		mov x0, #0
		b .Lexit_main
	.Lexit_main:
		ldr x29, [sp]
		ldr x30, [sp, #8]
		ldr x19, [sp, #16]
		ldr x20, [sp, #24]
		ldr x21, [sp, #32]
		ldr x22, [sp, #40]
		ldr x23, [sp, #48]
		ldr x24, [sp, #56]
		ldr x25, [sp, #64]
		ldr x26, [sp, #72]
		ldr x27, [sp, #80]
		ldr x28, [sp, #88]
		add sp, sp, #96
		ret
	.size main, (. - main)
```
