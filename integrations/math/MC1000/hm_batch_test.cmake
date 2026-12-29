cmake_minimum_required(VERSION 3.21)
# Use redirected standard input to exercise the real CLI beyond shell limits.
function(check_batch name input expected_status expected_output)
  set(path "${CMAKE_CURRENT_BINARY_DIR}/hm-${name}.txt")
  file(WRITE "${path}" "${input}")
  execute_process(COMMAND "${HM_EXE}" --batch INPUT_FILE "${path}"
    RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE diagnostic TIMEOUT 30)
  file(REMOVE "${path}")
  string(REPLACE "\r\n" "\n" output "${output}")
  if(NOT "${status}" STREQUAL "${expected_status}" OR
     NOT "${output}" STREQUAL "${expected_output}")
    message(FATAL_ERROR "HM ${name} returned ${status} or incorrect output. ${diagnostic}")
  endif()
endfunction()

check_batch(operations "add .1 .2\nsub 1 .001\nmul -2 3.25\nsum -.02\ndot 1 10000000000000000 1 1 1 -10000000000000000\n"
  0 "0.3\n0.999\n-6.5\n-0.02\n1\n")
string(REPEAT "9" 100000 nines)
string(REPEAT "0" 100000 zeros)
check_batch(carry "add ${nines} 1\n" 0 "1${zeros}\n")
check_batch(incomplete_pair "dot 1 2 3\nadd 1 1\n" 1 "")
check_batch(invalid_decimal "mul 2 1..0\n" 1 "")
