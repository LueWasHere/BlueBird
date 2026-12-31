# Standard library

[Documentation](../README.md) · [Built-ins](../builtins/README.md)

Import the five dictionary helpers and `sum_from` explicitly from `std.collections` and [`repr`](string.md#repr) from `std.string`. Call other public functions directly. The compiler includes the module when
needed. An explicit import such as `from std.io import read_text` is optional.
Local declarations and explicit imports take precedence over default names.
See [module resolution](../language/README.md#local-modules) and
[library location](../../bluebird/std/README.md).

Each heading in a module links to a function with its declaration, behavior
and runnable example. An omitted type leaves that position unconstrained
by the declaration. Operations in the body can still require specific
types. A result of `none` means the call produces no value. A declared
`!IOError` identifies a catchable effect. Unannotated functions can also throw.
Wrong argument types and exhausted VM resources can terminate execution.

## [std.io](io.md)

[`open`](io.md#open) · [Handle methods](io.md#handle-methods) · [`read_text`](io.md#read_text) · [`write_text`](io.md#write_text) · [`append_text`](io.md#append_text)

## [std.path](path.md)

[`basename`](path.md#basename) · [`dirname`](path.md#dirname) · [`join_path`](path.md#join_path)

## [std.string](string.md)

[`starts_with`](string.md#starts_with) · [`ends_with`](string.md#ends_with) · [`find`](string.md#find) · [`trim`](string.md#trim) · [`split`](string.md#split) · [`join`](string.md#join)

[`byte_slice`](string.md#byte_slice) · [`slice_text`](string.md#slice_text) · [`lower`](string.md#lower) · [`upper`](string.md#upper) · [`replace`](string.md#replace) · [`repeat`](string.md#repeat)

## [std.collections](collections.md)

[`contains`](collections.md#contains) · [`count`](collections.md#count) · [`reverse`](collections.md#reverse) · [`sum`](collections.md#sum)

Explicit imports include [`keys`](collections.md#keys) · [`values`](collections.md#values) · [`items`](collections.md#items) · [`has_key`](collections.md#has_key) · [`get`](collections.md#get) · [`sum_from`](collections.md#sum_from).

## [std.math](math.md)

[`min`](math.md#min) · [`max`](math.md#max) · [`clamp`](math.md#clamp) · [`gcd`](math.md#gcd) · [`sign`](math.md#sign) · [`lcm`](math.md#lcm)
