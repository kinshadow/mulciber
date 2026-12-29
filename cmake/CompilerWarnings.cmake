# Applies the project's warning flags to a target. Call it on every target we own,
# never on third-party targets.
function(set_project_warnings target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /WX /permissive-)
  else()
    target_compile_options(
      ${target}
      PRIVATE -Wall
              -Wextra
              -Wpedantic
              -Wshadow
              -Wconversion
              -Wsign-conversion
              $<$<COMPILE_LANGUAGE:CXX>:-Wnon-virtual-dtor>
              $<$<COMPILE_LANGUAGE:CXX>:-Woverloaded-virtual>
              -Werror)
  endif()
endfunction()

# Rounds in the same way on all processors. Otherwise ARM ones do a multiplication and an addition in
# one step, and where two choices are equally good, another one can win.
function(calculate_alike target)
  if(NOT MSVC)
    target_compile_options(${target} PRIVATE -ffp-contract=off)
  endif()
endfunction()
