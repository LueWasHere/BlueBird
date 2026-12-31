# error: uninitialized field
class Entry
    init(skip)
        if skip { return }
        this.name = "a"
e = Entry(true)
