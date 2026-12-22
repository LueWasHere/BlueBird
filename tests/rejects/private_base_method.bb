# error: private method
class Base { priv fn f { return 0 } }
class Derived { init { super(Base) } }
print(Derived().f())
