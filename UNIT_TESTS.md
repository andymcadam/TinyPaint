# TinyPaint Unit Tests

This document explains how TinyPaint unit tests are structured and how to run them.

## Goal

The tests validate core canvas logic without launching the GUI window. They are designed to be lightweight and run quickly from the command line.

## How The Test Harness Works

The test program is implemented in [TinyPaintTests.c](TinyPaintTests.c).

Key design points:

- `#define TINYPAINT_TESTING` is set before including [TinyPaint.c](TinyPaint.c)
- [TinyPaint.c](TinyPaint.c) conditionally excludes `WinMainCRTStartup` when `TINYPAINT_TESTING` is defined
- This lets the tests call internal canvas functions directly in the same translation unit
- A tiny assertion macro (`ASSERT_TRUE`) records failures and prints readable messages
- The process exit code is `0` when all tests pass, and non-zero when any test fails

## What Is Tested

Current tests are in [TinyPaintTests.c](TinyPaintTests.c):

1. `TestResizeAndClear`
- Verifies canvas allocation succeeds
- Verifies `ClearCanvasSurface` turns every pixel white

2. `TestFloodFillBoundedArea`
- Builds a boxed border in black
- Calls `FloodFillCanvas` from the interior
- Verifies fill stays inside the border and does not leak through edges

3. `TestDrawStrokePaintsPixels`
- Draws a horizontal stroke with the pen tool
- Verifies that expected pixels are painted in the stroke path

## How To Run

Run all tests via the existing build script:

```bat
build.bat test
```

What this does:

1. Builds [TinyPaintTests.c](TinyPaintTests.c) into `TinyPaintTests.exe`
2. Runs `TinyPaintTests.exe`
3. Returns test process exit code to the shell

You can also run the test binary directly after building:

```bat
TinyPaintTests.exe
```

## Reading Failures

Each assertion failure prints a line like:

```text
FAIL: <message>
```

At the end, the runner prints either:

- `All TinyPaint unit tests passed.`
- `TinyPaint unit tests failed: <count>`

## Adding New Tests

Recommended pattern:

1. Add a `static void TestSomething(void)` function in [TinyPaintTests.c](TinyPaintTests.c)
2. Call `ResetCanvasState()` at the start of the test
3. Set up a small deterministic pixel scenario
4. Use `ASSERT_TRUE(...)` checks for behavior
5. Call the new test from `main`

Guidelines:

- Keep tests independent and deterministic
- Avoid GUI-window interaction in unit tests
- Prefer small canvas sizes for speed and clarity