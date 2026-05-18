BINARY := "main"
BUILD := "./build/"
SOURCE := "./src"

check:
    #!/bin/sh
    SDK_PATH=$(xcrun --show-sdk-path)
    find {{ SOURCE }} -type d -name build -prune -o -type f \( -name "*.h" -o -name "*.cpp" -o -name "*.hpp" \) -print0 \
        | xargs -0 -n1 include-what-you-use -isysroot $SDK_PATH -x c++-header -std=c++23 --

build:
    cmake -DCMAKE_BUILD_TYPE=Release -S {{ SOURCE }} -B {{ BUILD }}
    cmake --build {{ BUILD }}

run *ARGS:
    {{ BUILD }}{{ BINARY }} {{ ARGS }}

clean:
    rm -rf {{ BUILD }}
