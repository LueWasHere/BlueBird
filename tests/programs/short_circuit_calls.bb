# out: true false true
fn forbidden -> bool { panic ValueError("evaluated skipped operand") }
print(true or forbidden(), false and forbidden(), not false or forbidden())
