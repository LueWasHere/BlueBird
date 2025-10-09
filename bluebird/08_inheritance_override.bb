class Base
    fn &init { this.tag = "base" }
    fn who   { print(this.tag) }

class Sub {
    fn &init {
        super(Base);
        this.tag = "sub"
    }

    fn who { super(Base).who(); print("…and sub") }
}

b = Base()
b.who()        # base
s = Sub()
s.who()        # base \n …and sub
