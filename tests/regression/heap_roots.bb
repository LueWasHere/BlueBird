fn churn(n) {
    local = ["frame", [n]]
    if n > 0 { return [local, churn(n - 1)] }
    for i in 0..10000
        temp = ["discard" + "ed", [i]]
    return local
}

root = ["live" + "!", [1, 2]]
alias = ref root
result = ["operand" + "!", churn(3)]
print(alias[0], alias[1][1], result[0], result[1][0][1][0], result[1][1][1][1][0])
try {
    for i in 0..10000 { throw "caught" }
} catch message {
    print(message)
}
