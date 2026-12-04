# Regression guard for the legacy loader cleanup.
#
# Run with:
#   cmake -DCODE_DIR=<repo>/Code -P tests/tools/check_removed_legacy_surface.cmake
#
# Server sources must not reintroduce the removed legacy loaders, the dormant
# NPC export state or the production debug dumps. The content-pack migration
# sources and the client artifact generator are allowed to name the legacy
# artifact files because they are the replacement and the migration bridge.
#
# Legacy file names are checked as literal substrings (they live in string
# literals), while removed symbols use word boundaries so that a name such as
# BASE_ReadItemListFile is not mistaken for BASE_ReadItemList.

cmake_minimum_required(VERSION 3.25)

if(NOT DEFINED CODE_DIR)
  message(FATAL_ERROR "CODE_DIR must be set to the project Code directory")
endif()

if(NOT IS_DIRECTORY "${CODE_DIR}")
  message(FATAL_ERROR "code directory not found: ${CODE_DIR}")
endif()

set(removed_symbols
  "BASE_ReadSkillBin"
  "BASE_ReadItemList"
  "BASE_WriteMessageBin"
  "BASE_ReadMessageBin"
  "BASE_InitializeEffectName"
  "BASE_WriteInitItem"
  "BASE_ReadInitItem"
  "BASE_InitializeInitItem"
  "BASE_GetHttpRequest"
  "WriteHeader"
  "file_exists"
  "ReadRegion"
  "DropList"
  "LevelList"
  "MAPREGION"
  "pRegion"
  "NumRegion"
)
string(JOIN "|" removed_symbol_pattern ${removed_symbols})

set(legacy_files
  "SkillData.bin"
  "ItemList.bin"
  "ExtraItem.bin"
  "UI/strdef.bin"
  "InitItem.bin"
  "TesteDie.txt"
  "AttackDieTeste.txt"
  "Gethalf.txt"
  "Regions.txt"
  "./Drop"
  "./LevelList"
)

file(GLOB_RECURSE sources "${CODE_DIR}/*.h" "${CODE_DIR}/*.cpp")
list(SORT sources)

set(problems "")
set(scanned 0)

foreach(file ${sources})
  file(RELATIVE_PATH relative "${CODE_DIR}" "${file}")

  # Migration/tool sources and the client artifact generator own the legacy
  # file names by design. They are not server loaders.
  if(relative MATCHES "^(content|tools)[/\\\\]")
    continue()
  endif()

  file(READ "${file}" content)
  string(REPLACE "\r\n" "\n" content "${content}")
  string(REPLACE "\r" "\n" content "${content}")

  math(EXPR scanned "${scanned}+1")

  set(offset 0)
  set(line_number 0)
  string(LENGTH "${content}" content_length)

  while(offset LESS content_length)
    string(SUBSTRING "${content}" ${offset} -1 rest)
    string(FIND "${rest}" "\n" newline)

    if(newline EQUAL -1)
      set(line "${rest}")
      set(offset ${content_length})
    else()
      string(SUBSTRING "${rest}" 0 ${newline} line)
      math(EXPR offset "${offset}+${newline}+1")
    endif()

    math(EXPR line_number "${line_number}+1")

    if(line MATCHES "(^|[^A-Za-z0-9_])(${removed_symbol_pattern})([^A-Za-z0-9_]|$)")
      list(APPEND problems
        "${relative}:${line_number}: removed legacy symbol '${CMAKE_MATCH_2}'")
    endif()

    # NPCGENLIST::Offset is too generic to ban repository-wide; scope it to the
    # generator that owned the field.
    if(relative MATCHES "CNPCGene\\.(h|cpp)$")
      if(line MATCHES "(^|[^A-Za-z0-9_])Offset([^A-Za-z0-9_]|$)")
        list(APPEND problems
          "${relative}:${line_number}: removed NPCGENLIST field 'Offset'")
      endif()
    endif()

    foreach(legacy_file ${legacy_files})
      string(FIND "${line}" "${legacy_file}" position)
      if(NOT position EQUAL -1)
        list(APPEND problems
          "${relative}:${line_number}: removed legacy file '${legacy_file}'")
      endif()
    endforeach()
  endwhile()
endforeach()

list(LENGTH problems problem_count)

if(problem_count GREATER 0)
  message("legacy surface check failed: ${problem_count} offense(s) in server sources")
  foreach(problem ${problems})
    message("  ${problem}")
  endforeach()
  message(FATAL_ERROR "legacy surface check failed")
endif()

message("legacy surface check passed: ${scanned} server source files are free of removed legacy loaders")
