#!/bin/bash

# #! 是shebang, 必须出现在文件的第一行前两个字符。它告诉操作系统：这个文件应该用后面指定的解释器来执行。

set -e # 失败，脚本立即退出

if [ ! -d `pwd`/build ]; then
    mkdir `pwd`/build
fi

rm -rf `pwd`/build/*

cd `pwd`/build &&
    cmake .. &&
    make

cd ..

# 把头文件拷贝至 /usr/include/mymuduo so库拷贝到 /usr/lib PATH 中

if [ ! -d /usr/include/mymuduo ]; then
    mkdir /usr/include/mymuduo
fi

for header in `ls *.h`
do
    cp $header /usr/include/mymuduo
done

cp `pwd`/lib/libmymuduo.so /usr/lib

# 刷新一下
ldconfig