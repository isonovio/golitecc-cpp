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

test TARGET="StackLlvm":
    #!/usr/bin/env fish
    set pass 0
    set fail 0
    set tmp (mktemp)

    for dir in test/benchmarks/*/
        set name (basename $dir)
        set src $dir$name.golite

        printf "TEST    %-20s" $name

        {{ BUILD }}{{ BINARY }} -T {{ TARGET }} $src 2>/dev/null
        set ll $src.ll

        if not test -f $ll
            printf " FAIL (compile)\n"
            set fail (math $fail + 1)
            continue
        end

        lli $ll < $dir/input > $tmp 2>/dev/null
        rm -f $ll

        if diff -q $tmp $dir/output >/dev/null 2>&1
            printf " PASS\n"
            set pass (math $pass + 1)
        else
            printf " FAIL\n"
            set fail (math $fail + 1)
            diff -y --suppress-common-lines $tmp $dir/output
        end
    end

    rm -f $tmp
    printf "\npassed: %d  failed: %d\n" $pass $fail
