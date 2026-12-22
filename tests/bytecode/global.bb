x = 10
fn advance()
    global x = x + 1
advance()
print(x)
alias = ref x
@alias = 20
advance()
print(x, alias)

items = [1]
fn replace()
    global items = [2]
fn inspect()
    print(items)
replace()
append(items, 3)
inspect()
