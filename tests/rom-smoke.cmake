cmake_minimum_required(VERSION 3.10)

if(NOT IS_ABSOLUTE "${ROM_SMOKE_DIRECTORY}")
    message(FATAL_ERROR "ROM_SMOKE_DIRECTORY must be an absolute path.")
endif()

file(MAKE_DIRECTORY "${ROM_SMOKE_DIRECTORY}")
# Hold the lock through validation so separate CTest processes can share the directory.
file(LOCK "${ROM_SMOKE_DIRECTORY}/rom-smoke.lock" GUARD PROCESS TIMEOUT 30)

set(rom_path "${ROM_SMOKE_DIRECTORY}/output.nes")
if(IS_DIRECTORY "${rom_path}" AND NOT IS_SYMLINK "${rom_path}")
    message(FATAL_ERROR "Cannot clear stale ROM output at ${rom_path}: it is a directory.")
endif()
file(REMOVE "${rom_path}")
if(EXISTS "${rom_path}" OR IS_SYMLINK "${rom_path}")
    message(FATAL_ERROR "Cannot clear stale ROM output at ${rom_path}.")
endif()

execute_process(
    COMMAND "${NESASM_EXECUTABLE}"
    WORKING_DIRECTORY "${ROM_SMOKE_DIRECTORY}"
    RESULT_VARIABLE result
)
if(NOT "${result}" STREQUAL "0")
    message(FATAL_ERROR "nesasm invocation failed (result: ${result}).")
endif()
if(NOT EXISTS "${rom_path}" OR IS_DIRECTORY "${rom_path}")
    message(FATAL_ERROR "nesasm did not create a fresh ROM file at ${rom_path}.")
endif()

file(READ "${rom_path}" rom_hex HEX)
string(LENGTH "${rom_hex}" hex_length)
math(EXPR rom_size "${hex_length} / 2")
if(rom_size LESS 16)
    message(FATAL_ERROR "Incomplete iNES header in ${rom_path}: expected 16 bytes, found ${rom_size}.")
endif()

string(SUBSTRING "${rom_hex}" 0 8 magic)
if(NOT magic STREQUAL "4e45531a")
    message(FATAL_ERROR "Invalid iNES magic in ${rom_path}: expected 4e45531a, found ${magic}.")
endif()

# Convert each nibble separately because CMake 3.10 math accepts decimal literals.
function(decode_hex_byte hex_byte output)
    string(SUBSTRING "${hex_byte}" 0 1 high_digit)
    string(SUBSTRING "${hex_byte}" 1 1 low_digit)
    string(FIND "0123456789abcdef" "${high_digit}" high)
    string(FIND "0123456789abcdef" "${low_digit}" low)
    math(EXPR value "16 * ${high} + ${low}")
    set(${output} "${value}" PARENT_SCOPE)
endfunction()

# Each header byte is represented by two hex digits. Bank counts are at bytes 4 and 5.
string(SUBSTRING "${rom_hex}" 8 2 prg_hex)
string(SUBSTRING "${rom_hex}" 10 2 chr_hex)
decode_hex_byte("${prg_hex}" prg_banks)
decode_hex_byte("${chr_hex}" chr_banks)

# nesasm emits trainer-free iNES with 16 KiB PRG banks and 8 KiB CHR banks.
math(EXPR expected_size "16 + 16384 * ${prg_banks} + 8192 * ${chr_banks}")
if(NOT rom_size EQUAL expected_size)
    message(FATAL_ERROR
        "iNES ROM length mismatch in ${rom_path}: expected ${expected_size} bytes, found ${rom_size}."
    )
endif()
