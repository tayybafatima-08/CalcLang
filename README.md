# CalcLang

A terminal-based mathematical expression REPL built in C++ from scratch — no external libraries.

## Build
g++ -std=c++17 calclang.cpp -o calclang

## Run
./calclang

## Features
- Arithmetic with correct precedence: + - * / ^ ()
- Named variables: let x = 5
- ans keyword for last result
- History: history | recall n | clear
- Functions: sin, cos, tan, sqrt, abs
- Numerical derivative: diff x^2 at 3
- Save/load variables to disk: save file.txt | load file.txt