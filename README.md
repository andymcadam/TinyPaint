# TinyPaint

TinyPaint is a deliberately small Paint-style Win32 program written in plain C against User32 and GDI.

## What it does

- Draws directly into an in-memory 32-bit bitmap
- Provides Pen, Brush, Erase, Fill, and Clear tools
- Saves the current canvas as a BMP file with File -> Save As...
- Uses a simple retro layout with a left tool rail and bottom color palette
- Avoids MFC, .NET, ATL, and common controls

## Build

From a Developer Command Prompt or any shell with MinGW-w64 GCC on `PATH`:

```bat
build.bat
```

`build.bat` prefers GCC because the resulting executable is usually smaller with the included size-oriented flags.

## Unit Tests

Run:

```bat
build.bat test
```

This builds and runs a small console test binary that validates core canvas logic (resize/clear, flood fill, and stroke drawing).

## Notes on size

- The app uses only `kernel32`, `user32`, and `gdi32`
- The source defines its own `WinMainCRTStartup`, so it does not need the C runtime startup code
- The smallest builds usually come from MinGW-w64 with `-Os -s -nostdlib`