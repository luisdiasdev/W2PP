# Spec Delta

## ADDED Requirements

### Requirement: Pointer-width portability

Project sources SHALL NOT convert pointers to 32-bit integers or use pointer
size as an object size on any supported target. The Windows x64 and Linux
x86_64 builds SHALL compile without pointer-truncation diagnostics and without
GCC `-fpermissive`, and the platform-dependency check SHALL fail when a
pointer-to-int cast is reintroduced.

#### Scenario: Pointer-to-int cast is added

- **WHEN** a project source adds a cast such as `(int)&value` or `(int)pointer`
- **THEN** the platform-dependency check fails and names the offending file and line

#### Scenario: Windows x64 warnings

- **WHEN** the project sources are compiled for Windows x64
- **THEN** no C4311/C4312/C4302 pointer-truncation diagnostic is produced for a project source

#### Scenario: Linux x86_64 compile

- **WHEN** the shared sources are compiled for Linux x86_64
- **THEN** the compiler reports no pointer-truncation error and no permissive-mode override is required

#### Scenario: Fixed-size object copy

- **WHEN** a fixed-size record or item is copied
- **THEN** the copy uses the object size or a direct assignment rather than the size of a pointer

#### Scenario: Packet length uses the message object

- **WHEN** a handler sends a stack-allocated protocol message
- **THEN** the length is the message object's size, not the size of the pointer that refers to it

### Requirement: Portable source encoding

Source files SHALL compile under the compiler's default source encoding or be
converted explicitly. Legacy non-UTF-8 comment text that the supported
toolchains accept MAY remain, and content files SHALL continue to be read and
written byte-for-byte without transcoding.

#### Scenario: Non-UTF-8 source text

- **WHEN** the Linux and Windows toolchains compile the shared sources
- **THEN** no source file contains invalid text for the compiler's default input encoding

#### Scenario: Existing CP949 comments

- **WHEN** a shared source contains legacy CP949 comment bytes that the supported GCC version accepts
- **THEN** the Windows x64 and Linux x86_64 builds succeed without transcoding runtime content files

#### Scenario: Content bytes are preserved

- **WHEN** a CP949/ANSI content file is read or written
- **THEN** its bytes are preserved and no encoding conversion is applied

#### Scenario: New non-ASCII source text

- **WHEN** a developer adds non-ASCII text to a project source file
- **THEN** the file is stored as UTF-8 or the project documents and applies an explicit input encoding for it
