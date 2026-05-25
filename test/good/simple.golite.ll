; Auto-Generated LLVM IR

source_filename = "simple.golite"
target triple = ""

; Type Definitions
%struct_Point2D = type { i64, i64 }
%struct_TwoPoints = type { %struct_Point2D*, %struct_Point2D* }

; Global Variables
@_scan = common global i64 0
@globalSc = common global i64 0

; Static Strings
@_str_0 = private unnamed_addr constant [4 x i8] c"%ld\00"
@_str_1 = private unnamed_addr constant [4 x i8] c"%ld\00"

; Function Definitions
define i64 @abs() {
  L0:
    %_r3 = icmp eq i64 0, 0
    br i1 %_r3, label %L1, label %L2
  L1:
    br label %L3
  L2:
    br label %L3
  L3:
    %_r5 = phi i64 [1, %L1], [2, %L2]
    ret i64 %_r5
}
define i64 @fabs() {
  L0:
    ret i64 100
}
define void @scanners() {
  L0:
    %_r1 = getelementptr [4 x i8], [4 x i8]* @_str_0, i32 0, i32 0
    call i32 (i8*, ...) @scanf(i8* %_r1, i64* @_scan)
    %_r2 = load i64, i64* @_scan
    %_r3 = getelementptr [4 x i8], [4 x i8]* @_str_0, i32 0, i32 0
    call i32 (i8*, ...) @scanf(i8* %_r3, i64* @_scan)
    %_r4 = load i64, i64* @_scan
    store i64 %_r4, i64* @globalSc
    ret void
}
define void @mallocAndFree() {
  L0:
    %_r1 = call i8* (i32) @malloc(i32 16)
    %_r2 = bitcast i8* %_r1 to %struct_Point2D*
    %_r4 = bitcast %struct_Point2D* %_r2 to i8*
    call void (i8*) @free(i8* %_r4)
    ret void
}
define i64 @main() {
  L0:
    %_r1 = add i64 3, 4
    %_r2 = add i64 %_r1, 5
    %_r5 = mul i64 0, 2
    %_r6 = sub i64 0, 1
    %_r7 = sdiv i64 %_r5, %_r6
    %_r8 = sub i64 %_r2, %_r7
    %_r10 = xor i1 1, 1
    %_r11 = getelementptr [4 x i8], [4 x i8]* @_str_1, i32 0, i32 0
    call i32 (i8*, ...) @printf(i8* %_r11, i64 %_r2)
    ret i64 0
}

; Function Declarations
declare i8* @malloc(i32)
declare void @free(i8*)
declare i32 @printf(i8*, ...)
declare i32 @scanf(i8*, ...)
