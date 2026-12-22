class Animal
    priv name: string = "unnamed"
    fn &init(name: string) { this.name = name }
    fn speak { print("animal") }
    fn label { return this.name }

class Dog {
    pub count: int32 = 0
    fn &init(name)
        super(Animal, name)
        priv this.sound = "woof"
    priv fn bark { return this.sound }
    fn speak {
        this.count = this.count + 1
        print(f"{this.label()}: {this.bark()}")
    }
    fn both { super(Animal).speak(); this.speak() }
    fn kind -> string { return "dog" }
}

Alias = Dog
a = Alias("Max")
b = a
a.both()
print(a.count, b.count, Dog.kind())
r = ref a
r.speak()
print(a.count, a.label())
fn announce(animal: Animal) { animal.speak() }
announce(a)
print(a.count)
