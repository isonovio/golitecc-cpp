## code
- trailing return type
```C++
auto foo(Arg1 a1, Arg2 a2, ...) -> ReturnType {}
```
- explicitly calling constructors
```c++
auto v = std::vector{1, 2, 3};
```
- prefer modern alternatives
    - `std::print`, `std::format`

## project
- small headers + do one thing
- overall namespace `golite`
