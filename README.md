# Library Management System in C

Live demo: https://c-library-system.vercel.app

Manage books, members, loans and late fines. The same C code runs as:

- a **terminal program** that saves to `data/library.dat`
- a **website**, compiled to WebAssembly, that saves in the visitor's browser

## Features

- Add, edit, remove and search books
- Add, edit (website) and remove members
- Issue and return books, with a history of past loans
- 14-day loans, up to 3 books per member, Rs 10 fine per day late
- No new loans for a member with an overdue book
- Move data between the website and the terminal with one file

To change the loan rules, edit the values at the top of `src/library.h`.

## Run in the terminal

Linux, macOS or WSL:

    make run

Windows with MinGW GCC:

    gcc -std=c11 -O2 -o library.exe src/main.c src/library.c
    .\library.exe

Run it from the project folder so it can find `data/`.

## Run the website on your computer

    python -m http.server 3000 --directory public

Open http://localhost:3000. Opening `index.html` directly does not work,
because browsers do not load WebAssembly from `file://` pages.

## Put it on GitHub

Create an empty repository on GitHub, then from this folder:

    git init
    git add .
    git commit -m "Library management system in C"
    git branch -M main
    git remote add origin https://github.com/ZAHEER-ALI-github-Account/C_Library_System.git
    git push -u origin main

## Deploy on Vercel

1. Go to https://vercel.com/new and import the repository.
2. Leave every setting as it is. `vercel.json` already has them.
3. Choose **Deploy**.

Each later push to `main` deploys again.

## After changing the C code

Vercel serves the compiled `public/library.wasm`; it does not compile C.
Rebuild that file and commit it:

    pip install ziglang
    make wasm

Without `make` (Windows):

    python -m ziglang cc -target wasm32-wasi -mexec-model=reactor -std=c11 -Os -s -o public/library.wasm src/wasm_api.c src/library.c

Run the tests with `make test`.

## How it is organised

| File | What it does |
| --- | --- |
| `src/library.c`, `library.h` | All the rules and data: structs, dynamic arrays, search, fines, saving |
| `src/main.c` | Terminal menu and file reading/writing |
| `src/wasm_api.c` | Functions the website calls |
| `public/` | The website: HTML, CSS, JavaScript and the compiled C |
| `tests/test_library.c` | Tests for the rules |

## Limits

The website has no server or shared database. Each browser has its own copy of
the data, and there is no login, so do not use it for a real multi-user library.

Fonts: Zilla Slab and Atkinson Hyperlegible, under the licences in `public/fonts`.
