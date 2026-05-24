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
    - e.g., `std::print`, `std::format`

- use namespaces instead of prefixes
    - e.g., `sema::Type` instead of `SemaType`

## project
- split code into small headers files, each only doing one thing
- overall namespace `golite`
