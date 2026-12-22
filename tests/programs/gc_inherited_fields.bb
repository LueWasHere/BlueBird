# out: base derived
class Parent
    init { this.label = "ba" + "se" }
class Child {
    init { super(Parent); this.extra = "de" + "rived" }
}
obj = Child()
for i in 0..3000
    tmp = Child()
print(obj.label, obj.extra)
