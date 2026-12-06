# platform/win32-free-code Specification

## Purpose

Ensures project-owned source code no longer calls Win32 or Winsock directly, and that filesystem, clock, path and diagnostic behavior rely on portable wrappers with defined outcomes on Windows x64 and Linux x86_64.

## Requirements

### Requirement: No direct Win32 or Winsock usage in project sources

Source files owned by the project SHALL NOT include Windows platform headers or invoke Windows/Winsock API functions directly, and shared sources SHALL NOT depend on MSVC-only CRT headers or functions. Any platform capability SHALL be reached through a project wrapper, and the dependency check SHALL fail the build when a direct or MSVC-only usage is reintroduced.

#### Scenario: Direct platform include is added

- **WHEN** a project source or header adds an include for Windows, Winsock, windowsx, mmsystem or the Win32 CRT I/O header
- **THEN** the dependency check fails and names the offending file

#### Scenario: Direct platform call is added

- **WHEN** a project source calls a Win32 file, window, dialog, timer, socket or path function directly
- **THEN** the dependency check fails and names the offending symbol

#### Scenario: MSVC-only CRT usage is added

- **WHEN** a shared source adds an MSVC-only CRT header or function outside a platform wrapper
- **THEN** the cross-platform dependency check or the Linux build fails and names the offending file

#### Scenario: Third-party internals are not counted

- **WHEN** a third-party header internally uses the platform API
- **THEN** the check does not flag it, because only project-owned code is in scope

### Requirement: Portable binary file access

Reading and writing fixed-size binary records SHALL preserve existing byte semantics: binary mode, exact record sizes, explicit seek and size queries, and detection of failed reads or writes. Failures SHALL be reported to the caller instead of being ignored.

#### Scenario: Short write

- **WHEN** a record write completes with fewer bytes than requested
- **THEN** the wrapper reports failure and the caller can log or abort the save

#### Scenario: Missing file

- **WHEN** a read is requested for a path that does not exist
- **THEN** the wrapper reports a not-found result without terminating the process

#### Scenario: Byte-identical persistence

- **WHEN** an account, character or capsule record is written and read back through the wrapper
- **THEN** the bytes and record size match the legacy on-disk format exactly

### Requirement: Portable directory and file management

Directory enumeration, file existence, rename and delete operations SHALL expose the same observable outcomes as the previous platform calls on each supported platform, including the platform's path case rules (case-insensitive on Windows, case-sensitive on Linux) and the distinction between "not found" and "operation failed".

#### Scenario: Bulk import scans a directory

- **WHEN** the import directory contains files
- **THEN** enumeration returns the same set the legacy directory scan returned and processes them in the established order

#### Scenario: Rename into a missing directory

- **WHEN** a processed file cannot be moved to its archive location
- **THEN** the wrapper reports failure and the caller logs it while leaving the source file in place

#### Scenario: File is already absent

- **WHEN** deletion is requested for a file that no longer exists
- **THEN** the result distinguishes absence from an access failure

#### Scenario: Path case rules

- **WHEN** two file names differ only by letter case
- **THEN** Windows resolves them as the same path and Linux resolves them as distinct paths

### Requirement: Executable-relative working directory

On startup the process SHALL set its working directory to the executable's directory, as the legacy host did, so existing relative data paths (`../../Common`, `./account`, `./char`, `./Log`, configuration files) resolve unchanged.

#### Scenario: Launch from a different directory

- **WHEN** the executable is launched with a working directory other than its own folder
- **THEN** data files are still located relative to the executable directory

#### Scenario: Executable path unavailable

- **WHEN** the executable directory cannot be determined or entered
- **THEN** startup reports the failure and exits non-zero rather than silently using an unexpected directory

### Requirement: Monotonic and calendar time

The runtime SHALL provide a monotonic millisecond clock for elapsed-time logic and a local calendar time for log naming and scheduled events. Elapsed-time values SHALL preserve the width and wrap behavior expected by existing comparisons.

#### Scenario: Elapsed-time comparison

- **WHEN** a handler compares a stored timestamp with the current monotonic value
- **THEN** the comparison uses the same millisecond unit and unsigned width as before

#### Scenario: Log file naming

- **WHEN** a new daily log is started
- **THEN** its name contains the local date fields in the existing format

### Requirement: Non-blocking delays

Waiting SHALL be implemented as scheduled work on the event loop, not as a process-wide sleep, in any path that runs on the event-loop thread. Consecutive attempts that previously used a fixed delay SHALL preserve the same spacing.

#### Scenario: Retry spacing

- **WHEN** a reconnection path schedules a retry after a delay
- **THEN** the retry occurs after the same interval without stalling other sessions

### Requirement: Diagnostics replace modal dialogs

Every former modal-dialog path SHALL become a non-blocking diagnostic. Fatal initialization failures SHALL log and terminate with a non-zero status; non-fatal conditions SHALL log and continue. Shutdown confirmation SHALL become an explicit operator command or signal.

#### Scenario: Missing content file at boot

- **WHEN** a required content file is missing during initialization
- **THEN** the server writes a diagnostic naming the file and exits non-zero instead of waiting for a user to dismiss a dialog

#### Scenario: Non-fatal warning

- **WHEN** an optional integration or file is unavailable
- **THEN** the server logs the condition and continues running

### Requirement: Status text without a window

Status text previously pushed to a window caption SHALL be written to the operator console and/or the active log stream, retaining the same content and ordering.

#### Scenario: Status update

- **WHEN** a log or status update occurs
- **THEN** the text appears in the console/log sink and no window handle is required

### Requirement: Portable runtime paths

Runtime log, day-log, chat-log, item-log and dump paths SHALL use platform-neutral path separators and SHALL resolve to the existing logical directories on every supported target.

#### Scenario: Linux log creation

- **WHEN** a server starts and writes its first dated log on Linux
- **THEN** the file appears under `./Log`, `./DayLog`, `./chat_log` or `./item_log` and not as a file whose name contains literal backslashes

#### Scenario: Windows log path unchanged

- **WHEN** a server writes logs on Windows
- **THEN** the same logical directories and file names are used as before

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
