# out: invalid id
# out: 3
class User
    init(id)
        guard id > 0 else { throw InputError("invalid id") }
        this.id = id
try { invalid = User(0) }
catch err: InputError { print(err.message) }
print(User(3).id)
