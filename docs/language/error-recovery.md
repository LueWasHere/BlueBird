# Recoverable runtime errors

New builds opt in automatically. Legacy images retain their original fatal diagnostics.

| Error | Operation |
|---|---|
| KeyError | Missing dictionary read or duplicate dictionary key during construction |
| IndexError | Out-of-bounds integer index in a list, string or byte sequence, including list writes |
| ValueError | Malformed numeric text, invalid string length for char, or integer outside the byte range during bytes conversion |
| OverflowError | Explicit numeric cast outside its target range or arithmetic overflow |
| ZeroDivisionError | Division or remainder by zero |

These errors follow ordinary throw rules, including catch, rethrow, effect checks and uncaught diagnostics. Failed indexing leaves the destination unchanged. Already completed operand effects remain visible. A new dictionary key can still be inserted by assignment.

Wrong operand types, annotation violations, invalid references, immutable writes, explicit panic and VM resource failures remain fatal. Syntax and verification errors precede execution.
