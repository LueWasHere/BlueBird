# Running BlueBird tests

From the repository root, run `make test` for the C unit tests and the
CLI suite. Run `make sanitize` for the instrumented build. To run one
program directly after building, use the path shown in the index below.

```sh
build/bluebird tests/programs/fibonacci_boundary.bb
build/bluebird tests/rejects/duplicate_init.bb
make test-selfhosted SELFTEST_FILTER=corpus
make test-selfhosted SELFTEST_FILTER=sdk
```

- [test_sdk.bb](selftest/test_sdk.bb) stages and relocates the SDK in a temporary directory.
  It uses the installed compiler, headers and example to build a provider
  outside the checkout. The consuming machine needs Make and a C17 compiler.
- [programs](programs/) contains standalone examples. Each `# out: ` line
  describes one expected line of standard output, in order.
- [rejects](rejects/) contains deliberate failures. Each first-line
  `# error: ` comment gives a required diagnostic substring. The runner
  also checks exit status 1, the filename, line and display column, the
  original source line, caret alignment and empty standard output.
  Location tests exercise truncated files, CRLF, tabs, Unicode,
  interpolation, semantic errors and VM failures.
- Both directories are discovered automatically. Every file runs in a
  separate subprocess with a bounded timeout. A crash, sanitizer report,
  timeout or unexpected diagnostic fails the run.
- [integration](integration/) and [regression](regression/) keep their
  existing expectations in [test_examples.bb](selftest/test_examples.bb).

## Phase 2 stress tests

`make test` includes [test_runtime.bb](selftest/test_runtime.bb). Run it separately with
`make test-selfhosted SELFTEST_FILTER=runtime` after a normal build. The tests generate
large programs in temporary files, including a 1 MiB comment, more than
16,000 instructions, 300 functions and 10,000 consecutive branches.
The memory exhaustion test limits one Linux child to 64 MiB of virtual
address space. It runs only in the normal build because AddressSanitizer
reserves a large virtual address range.

Run `BLUEBIRD_GC_STATS=1 build/bluebird tests/stress/unwind.bb` to trace
the [unwinding workload](stress/unwind.bb). Each collection reports live
managed bytes and the number of reclaimed objects on stderr. These
counts exclude compiler storage, frame buffers and allocator overhead.
The test compares early and late live data after warmup. The C heap
test separately checks that 100 batches of temporary allocations return
to the same live byte count and dropping the last root returns it to zero.

## Original source examples

[tests/original](original/) preserves all 12 files from
[ddcc01a](https://github.com/LueWasHere/BlueBird/tree/ddcc01a/bluebird/examples).
The runner checks their SHA-256 digests before running the exact bytes.
Keep these files unchanged. Edit [the current examples](../bluebird/examples/)
when the language evolves.

Example 06 intentionally writes to an immutable binding. Examples 07, 08
and 99 use the retired constructor spelling, and 10 uses the old error
name. Tests check those historical diagnostics separately from current syntax.

The runner also executes every current example directly. Example 09 gets
a second run that prints the declared values. Example 10 checks both loops
from 0 through 93 against a direct integer arithmetic oracle and the recursive
version from 0 through 12. Example 99 exercises the scope demonstration
and runs its invalid calls and immutable assignment in separate processes.

## README conformance

[fib_naive.bb](readme/fib_naive.bb) and
[fib_idiomatic.bb](readme/fib_idiomatic.bb) contain the exact documented
functions. The runner checks them against the root README and appends
a call in a temporary file for each input. The original files are unchanged.

| Input | Expected result |
| --- | --- |
| 0, 1, 2 | 0, 1, 1 |
| 10, 47 | 55, 2971215073 |
| 92 | 7540113804746346429 |
| 93 | 12200160415121876738 |
| 94 | Panic for an out-of-range input |

Both loops return the second accumulator after starting at index 1.
This avoids computing F(94) while returning F(93). The explicit zero
case handles the empty prefix. All 16 invocations must pass, including
the two expected panics. Strict mode also rejects any known failure.

## Standalone file index

### Programs

- [account.bb](programs/account.bb)
- [alias_rebind.bb](programs/alias_rebind.bb)
- [append_detach.bb](programs/append_detach.bb)
- [append_through.bb](programs/append_through.bb)
- [argument_order.bb](programs/argument_order.bb)
- [argument_snapshot.bb](programs/argument_snapshot.bb)
- [binary_local_rhs.bb](programs/binary_local_rhs.bb)
- [binary_search.bb](programs/binary_search.bb)
- [bytes.bb](programs/bytes.bb)
- [catch_iteration.bb](programs/catch_iteration.bb)
- [class_alias.bb](programs/class_alias.bb)
- [constructor_forms.bb](programs/constructor_forms.bb)
- [constructor_throw.bb](programs/constructor_throw.bb)
- [cow_ownership.bb](programs/cow_ownership.bb)
- [decimal_binary64.bb](programs/decimal_binary64.bb)
- [decimal_exponent.bb](programs/decimal_exponent.bb)
- [deep_sum.bb](programs/deep_sum.bb)
- [detach_immutable_list.bb](programs/detach_immutable_list.bb)
- [dict_detach.bb](programs/dict_detach.bb)
- [dict_write_through.bb](programs/dict_write_through.bb)
- [direct_field_rhs.bb](programs/direct_field_rhs.bb)
- [division_signs.bb](programs/division_signs.bb)
- [escaped_catch.bb](programs/escaped_catch.bb)
- [escaped_dict_iterator.bb](programs/escaped_dict_iterator.bb)
- [escaped_list.bb](programs/escaped_list.bb)
- [escaped_list_iterator.bb](programs/escaped_list_iterator.bb)
- [escaped_loop_local.bb](programs/escaped_loop_local.bb)
- [escaped_range_iterator.bb](programs/escaped_range_iterator.bb)
- [euclid.bb](programs/euclid.bb)
- [example_syntax.bb](programs/example_syntax.bb)
- [exception_translation.bb](programs/exception_translation.bb)
- [fibonacci_boundary.bb](programs/fibonacci_boundary.bb)
- [fizzbuzz.bb](programs/fizzbuzz.bb)
- [float_rounding.bb](programs/float_rounding.bb)
- [frame_reuse.bb](programs/frame_reuse.bb)
- [gc_error.bb](programs/gc_error.bb)
- [gc_inherited_fields.bb](programs/gc_inherited_fields.bb)
- [gc_suspended_frame.bb](programs/gc_suspended_frame.bb)
- [guards.bb](programs/guards.bb)
- [handler_in_loop.bb](programs/handler_in_loop.bb)
- [histogram.bb](programs/histogram.bb)
- [insertion_sort.bb](programs/insertion_sort.bb)
- [instance_copy_control.bb](programs/instance_copy_control.bb)
- [interpolation_fields.bb](programs/interpolation_fields.bb)
- [lexical_boundaries.bb](programs/lexical_boundaries.bb)
- [list_detach.bb](programs/list_detach.bb)
- [list_write_through.bb](programs/list_write_through.bb)
- [loop_dead_iterator.bb](programs/loop_dead_iterator.bb)
- [loop_ref_reset.bb](programs/loop_ref_reset.bb)
- [loop_reference.bb](programs/loop_reference.bb)
- [matrix_sum.bb](programs/matrix_sum.bb)
- [nested_field_rhs.bb](programs/nested_field_rhs.bb)
- [nested_field_throw.bb](programs/nested_field_throw.bb)
- [nested_field_write.bb](programs/nested_field_write.bb)
- [nested_format.bb](programs/nested_format.bb)
- [nested_loops.bb](programs/nested_loops.bb)
- [nested_objects.bb](programs/nested_objects.bb)
- [nested_receiver.bb](programs/nested_receiver.bb)
- [nested_receiver_result.bb](programs/nested_receiver_result.bb)
- [nested_receiver_unwind.bb](programs/nested_receiver_unwind.bb)
- [nested_this_receiver.bb](programs/nested_this_receiver.bb)
- [numeric_boundaries.bb](programs/numeric_boundaries.bb)
- [object_alias.bb](programs/object_alias.bb)
- [overrides.bb](programs/overrides.bb)
- [parallel_swap.bb](programs/parallel_swap.bb)
- [primes.bb](programs/primes.bb)
- [private_factory.bb](programs/private_factory.bb)
- [range_limits.bb](programs/range_limits.bb)
- [rebinding.bb](programs/rebinding.bb)
- [receiver_alias_replacement.bb](programs/receiver_alias_replacement.bb)
- [receiver_mutation.bb](programs/receiver_mutation.bb)
- [receiver_replacement.bb](programs/receiver_replacement.bb)
- [recursive_factorial.bb](programs/recursive_factorial.bb)
- [reference_escape.bb](programs/reference_escape.bb)
- [reference_rebind.bb](programs/reference_rebind.bb)
- [shared_alias.bb](programs/shared_alias.bb)
- [shared_alias_chain.bb](programs/shared_alias_chain.bb)
- [shared_escaped_ref.bb](programs/shared_escaped_ref.bb)
- [shared_list_write.bb](programs/shared_list_write.bb)
- [shared_rebind.bb](programs/shared_rebind.bb)
- [short_circuit_calls.bb](programs/short_circuit_calls.bb)
- [short_circuit_panic.bb](programs/short_circuit_panic.bb)
- [snapshot_iteration.bb](programs/snapshot_iteration.bb)
- [strings_utf8.bb](programs/strings_utf8.bb)
- [typed_rethrow.bb](programs/typed_rethrow.bb)
- [unsigned_operations.bb](programs/unsigned_operations.bb)
- [unused_global_reader.bb](programs/unused_global_reader.bb)
- [utf8_literal.bb](programs/utf8_literal.bb)

### Expected failures

- [addition_overflow.bb](rejects/addition_overflow.bb)
- [alias_write_to_copy.bb](rejects/alias_write_to_copy.bb)
- [append_immutable_target.bb](rejects/append_immutable_target.bb)
- [append_without_alias.bb](rejects/append_without_alias.bb)
- [argument_type_trace.bb](rejects/argument_type_trace.bb)
- [bad_escape.bb](rejects/bad_escape.bb)
- [block_scope.bb](rejects/block_scope.bb)
- [break_handler_cleanup.bb](rejects/break_handler_cleanup.bb)
- [break_outside_loop.bb](rejects/break_outside_loop.bb)
- [bytes_bool.bb](rejects/bytes_bool.bb)
- [bytes_high.bb](rejects/bytes_high.bb)
- [bytes_low.bb](rejects/bytes_low.bb)
- [bytes_write.bb](rejects/bytes_write.bb)
- [catch_scope.bb](rejects/catch_scope.bb)
- [class_mismatch.bb](rejects/class_mismatch.bb)
- [collection_index_type.bb](rejects/collection_index_type.bb)
- [comment_unterminated.bb](rejects/comment_unterminated.bb)
- [conditional_ref.bb](rejects/conditional_ref.bb)
- [conditional_type.bb](rejects/conditional_type.bb)
- [constructor_arity.bb](rejects/constructor_arity.bb)
- [continue_outside_loop.bb](rejects/continue_outside_loop.bb)
- [delayed_rethrow.bb](rejects/delayed_rethrow.bb)
- [dict_key_type.bb](rejects/dict_key_type.bb)
- [dict_without_alias.bb](rejects/dict_without_alias.bb)
- [divide_overflow.bb](rejects/divide_overflow.bb)
- [divide_zero.bb](rejects/divide_zero.bb)
- [duplicate_init.bb](rejects/duplicate_init.bb)
- [duplicate_key.bb](rejects/duplicate_key.bb)
- [duplicate_target.bb](rejects/duplicate_target.bb)
- [empty_index.bb](rejects/empty_index.bb)
- [empty_interpolation.bb](rejects/empty_interpolation.bb)
- [empty_statement.bb](rejects/empty_statement.bb)
- [error_mismatch.bb](rejects/error_mismatch.bb)
- [escaped_catch_trace.bb](rejects/escaped_catch_trace.bb)
- [escaped_constant.bb](rejects/escaped_constant.bb)
- [escaped_range.bb](rejects/escaped_range.bb)
- [extra_argument.bb](rejects/extra_argument.bb)
- [extra_brace.bb](rejects/extra_brace.bb)
- [field_range.bb](rejects/field_range.bb)
- [float_division_zero.bb](rejects/float_division_zero.bb)
- [float_to_int_overflow.bb](rejects/float_to_int_overflow.bb)
- [fn_init.bb](rejects/fn_init.bb)
- [format_specifier.bb](rejects/format_specifier.bb)
- [forward_call.bb](rejects/forward_call.bb)
- [function_binding.bb](rejects/function_binding.bb)
- [global_immutable.bb](rejects/global_immutable.bb)
- [global_indexed_field.bb](rejects/global_indexed_field.bb)
- [global_ref.bb](rejects/global_ref.bb)
- [global_replaces_alias.bb](rejects/global_replaces_alias.bb)
- [global_unknown.bb](rejects/global_unknown.bb)
- [grouped_integer.bb](rejects/grouped_integer.bb)
- [hex_numeric_string.bb](rejects/hex_numeric_string.bb)
- [immutable_alias.bb](rejects/immutable_alias.bb)
- [immutable_alias_chain.bb](rejects/immutable_alias_chain.bb)
- [immutable_alias_write.bb](rejects/immutable_alias_write.bb)
- [immutable_field.bb](rejects/immutable_field.bb)
- [immutable_list.bb](rejects/immutable_list.bb)
- [immutable_list_target.bb](rejects/immutable_list_target.bb)
- [immutable_nested_receiver.bb](rejects/immutable_nested_receiver.bb)
- [immutable_parent.bb](rejects/immutable_parent.bb)
- [immutable_receiver.bb](rejects/immutable_receiver.bb)
- [immutable_receiver_argument.bb](rejects/immutable_receiver_argument.bb)
- [implicit_callable.bb](rejects/implicit_callable.bb)
- [independent_error_traces.bb](rejects/independent_error_traces.bb)
- [index_without_alias.bb](rejects/index_without_alias.bb)
- [indexed_field.bb](rejects/indexed_field.bb)
- [indexed_method.bb](rejects/indexed_method.bb)
- [init_as_variable.bb](rejects/init_as_variable.bb)
- [init_direct_call.bb](rejects/init_direct_call.bb)
- [init_outside_class.bb](rejects/init_outside_class.bb)
- [init_result.bb](rejects/init_result.bb)
- [init_typed_argument.bb](rejects/init_typed_argument.bb)
- [int8_overflow.bb](rejects/int8_overflow.bb)
- [invalid_append.bb](rejects/invalid_append.bb)
- [invalid_error_payload.bb](rejects/invalid_error_payload.bb)
- [iterator_scope.bb](rejects/iterator_scope.bb)
- [large_unsigned_index.bb](rejects/large_unsigned_index.bb)
- [late_import.bb](rejects/late_import.bb)
- [legacy_constructor.bb](rejects/legacy_constructor.bb)
- [len_integer.bb](rejects/len_integer.bb)
- [literal_invocation.bb](rejects/literal_invocation.bb)
- [loop_element_type.bb](rejects/loop_element_type.bb)
- [main_arguments.bb](rejects/main_arguments.bb)
- [method_arity.bb](rejects/method_arity.bb)
- [missing_argument.bb](rejects/missing_argument.bb)
- [missing_brace.bb](rejects/missing_brace.bb)
- [missing_catch.bb](rejects/missing_catch.bb)
- [missing_indent.bb](rejects/missing_indent.bb)
- [missing_method.bb](rejects/missing_method.bb)
- [missing_return.bb](rejects/missing_return.bb)
- [missing_super.bb](rejects/missing_super.bb)
- [mixed_arithmetic.bb](rejects/mixed_arithmetic.bb)
- [mixed_comparison.bb](rejects/mixed_comparison.bb)
- [mixed_indent.bb](rejects/mixed_indent.bb)
- [multiply_overflow.bb](rejects/multiply_overflow.bb)
- [negate_minimum.bb](rejects/negate_minimum.bb)
- [negative_index.bb](rejects/negative_index.bb)
- [negative_product_overflow.bb](rejects/negative_product_overflow.bb)
- [nested_private_receiver.bb](rejects/nested_private_receiver.bb)
- [new_error_trace.bb](rejects/new_error_trace.bb)
- [newline_else.bb](rejects/newline_else.bb)
- [newline_operator.bb](rejects/newline_operator.bb)
- [newline_print.bb](rejects/newline_print.bb)
- [nonboolean_and.bb](rejects/nonboolean_and.bb)
- [nonboolean_if.bb](rejects/nonboolean_if.bb)
- [none_binding.bb](rejects/none_binding.bb)
- [none_return.bb](rejects/none_return.bb)
- [open_function.bb](rejects/open_function.bb)
- [open_interpolation.bb](rejects/open_interpolation.bb)
- [open_quote.bb](rejects/open_quote.bb)
- [panic_bypasses_catch.bb](rejects/panic_bypasses_catch.bb)
- [parameter_range.bb](rejects/parameter_range.bb)
- [private_base_field.bb](rejects/private_base_field.bb)
- [private_base_method.bb](rejects/private_base_method.bb)
- [private_constructor.bb](rejects/private_constructor.bb)
- [private_method.bb](rejects/private_method.bb)
- [private_read.bb](rejects/private_read.bb)
- [private_write.bb](rejects/private_write.bb)
- [readonly_error.bb](rejects/readonly_error.bb)
- [recursion_limit.bb](rejects/recursion_limit.bb)
- [reference_cycle.bb](rejects/reference_cycle.bb)
- [remainder_zero.bb](rejects/remainder_zero.bb)
- [replaced_index_alias.bb](rejects/replaced_index_alias.bb)
- [return_handler_cleanup.bb](rejects/return_handler_cleanup.bb)
- [return_type.bb](rejects/return_type.bb)
- [self_inheritance.bb](rejects/self_inheritance.bb)
- [shared_alias_overflow.bb](rejects/shared_alias_overflow.bb)
- [this_outside_class.bb](rejects/this_outside_class.bb)
- [top_level_return.bb](rejects/top_level_return.bb)
- [trailing_argument.bb](rejects/trailing_argument.bb)
- [trailing_element.bb](rejects/trailing_element.bb)
- [typed_alias.bb](rejects/typed_alias.bb)
- [typed_header.bb](rejects/typed_header.bb)
- [typed_panic.bb](rejects/typed_panic.bb)
- [typed_range.bb](rejects/typed_range.bb)
- [typed_rebind.bb](rejects/typed_rebind.bb)
- [typed_result_alias.bb](rejects/typed_result_alias.bb)
- [uint64_overflow.bb](rejects/uint64_overflow.bb)
- [uint64_underflow.bb](rejects/uint64_underflow.bb)
- [uncaught_throw.bb](rejects/uncaught_throw.bb)
- [undeclared_error.bb](rejects/undeclared_error.bb)
- [uninitialized_base.bb](rejects/uninitialized_base.bb)
- [unknown_key.bb](rejects/unknown_key.bb)
- [unknown_name.bb](rejects/unknown_name.bb)
- [unmatched_brace.bb](rejects/unmatched_brace.bb)
- [unmatched_throw.bb](rejects/unmatched_throw.bb)
- [unreachable_handler.bb](rejects/unreachable_handler.bb)
- [unsigned_float_negative.bb](rejects/unsigned_float_negative.bb)
- [unsigned_multiply.bb](rejects/unsigned_multiply.bb)
- [unsigned_negation_overflow.bb](rejects/unsigned_negation_overflow.bb)
- [unsigned_negative.bb](rejects/unsigned_negative.bb)
- [visibility_binding.bb](rejects/visibility_binding.bb)
- [void_value.bb](rejects/void_value.bb)
- [wrong_catch_type.bb](rejects/wrong_catch_type.bb)

## Documentation examples

Run `make docs-test` for the programmer guides. A fenced `bluebird` program
must be followed by **Output** in bold and a fenced `text` block containing
exact stdout, including newlines. Each example runs twice in separate
temporary directories, once as source and once through standalone BBVM.
The module example uses the sibling geometry fixture. Use relative paths
for scratch files. The runners use normal OS permissions.

The checks also compare public signatures against `bluebird/std/*.bb`,
check local link destinations and compare the vector snippets with the SDK
example. The full `make test` suite runs in CI and also exercises the vector
and callback examples with native providers.

## GitHub Actions

On pushes and pull requests to `dev` and `master`, the required `test`
check waits for the GCC suite, the Clang and bytecode comparison job,
and the sanitizer suite. Open the failed job for the diagnostic.
The comparison checks byte-for-byte image equality across compiler builds
and runs the GCC images with both Clang-built runners.

For a syntax change, add a small program with `# out: ` lines under
`tests/programs/`. Include an operation that uses the resulting value so
the test checks runtime behavior. Add invalid forms under `tests/rejects/`.
The corpus runner picks up both directories automatically.

To reproduce the compiler comparison from the repository root, run

```sh
builds=$(mktemp -d)
make clean
make CC=gcc
mv build "$builds/gcc"
make CC=clang
BB_GCC_BUILD="$builds/gcc" BB_CLANG_BUILD="$PWD/build" make CC=clang test-cross-compiler
make CC=clang test
```

### Extended checks

The GCC job runs on x86-64 and native ARM64. Both matrix entries must pass
for the required `test` check. Frozen images and seeded checks run during
`make test`. Run either separately with

```sh
make test-selfhosted SELFTEST_FILTER=compat
BB_TEST_SEED=42 make test-selfhosted SELFTEST_FILTER=seeded
```

The seeded suite uses an independent arithmetic oracle for source and both
bytecode runners. It verifies each image and checks rejected expressions
and truncated headers. Regular runs use 12 cases. Nightly runs use 1,000
cases under ASan and UBSan on `dev` at 06:23 UTC. Replay with the numeric
Actions run ID in `BB_TEST_SEED`, `BB_TEST_CASES=1000`, and
`SELFTEST_TIMEOUT_MS=600000`.

### Bytecode compatibility

The three stripped BBVM 0.1 images under `tests/compat` come from master
commit `3bde81142c2e3666ef9c7a3b6b484cd14dc8f58d`, before any tagged
release. They exercise class methods, exception handling and list search.
To reproduce one in a checkout of that commit, run `make` and then
`build/bluebird build tests/programs/account.bb --release --strip -o /tmp/account.bbc`.
Keep the original files when adding future release samples. An intentional
format break needs an explicit decision on support for the old images.

### PR benchmark results

The advisory job compares the proposed merge against the PR base on the
same runner. It checks output for gcd, primes and squares in source and
standalone VM modes. Each side builds its own release image before timing.
The job summary reports median wall time including process startup after
three warmups and 24 alternating samples per side. Slowdowns over 25%
whose paired 95% bootstrap interval excludes zero
produce warnings. Recheck on a quiet machine before drawing conclusions.

Build both checkouts with the same compiler, then run
`python3 tests/performance.py /path/to/base-checkout` from the candidate.
