# Spec Delta

## MODIFIED Requirements

### Requirement: Pointer-width portability

Project sources SHALL NOT convert pointers to 32-bit integers or use pointer
size as an object size. Both supported targets are 64-bit, so such a cast
truncates on every build; the Windows x64 and Linux x86_64 compilations SHALL
remain free of pointer-truncation diagnostics and of GCC `-fpermissive`, and
the platform-dependency check SHALL fail when a pointer-to-int cast is
reintroduced.

#### Scenario: Pointer-to-int cast is added

- **WHEN** a project source adds a cast such as `(int)&value` or `(int)pointer`
- **THEN** the platform-dependency check fails and names the offending file and line

#### Scenario: Windows x64 warnings

- **WHEN** the project sources are compiled for Windows x64
- **THEN** no C4311/C4312/C4302 pointer-truncation diagnostic is produced for a project source

#### Scenario: Linux x86_64 compile

- **WHEN** the shared sources are compiled for Linux x86_64
- **THEN** the compiler reports no pointer-truncation error and no permissive-mode override is required

#### Scenario: Pointer width on every supported target

- **WHEN** a project source assumes a pointer can be stored in a 32-bit integer
- **THEN** the assumption is rejected on both supported targets, because no build with 32-bit pointers exists any more

#### Scenario: Fixed-size object copy

- **WHEN** a fixed-size record or item is copied
- **THEN** the copy uses the object size or a direct assignment rather than the size of a pointer

#### Scenario: Packet length uses the message object

- **WHEN** a handler sends a stack-allocated protocol message
- **THEN** the length is the message object's size, not the size of the pointer that refers to it
