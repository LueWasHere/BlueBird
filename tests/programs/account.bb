# out: BalanceError: insufficient funds
# out: 15
class Account
    priv balance: int32 = 0
    init(start) { this.balance = start }
    fn withdraw(n) -> none | !BalanceError
        guard n <= this.balance else
            throw BalanceError("insufficient funds")
        this.balance = this.balance - n
    fn total { return this.balance }
account = Account(20)
account.withdraw(5)
try { account.withdraw(16) }
catch e: BalanceError { print(f"{e.type}: {e.message}") }
print(account.total())
