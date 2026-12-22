# out: bird
# out: bluebird
# out: animal
class Animal
    fn label { return "animal" }
class Bird
    init { super(Animal) }
    fn label { return "bird" }
    fn parent { return super(Animal).label() }
class BlueBird
    init { super(Bird) }
    fn label { return "bluebird" }
fn show(x: Animal) { print(x.label()) }
show(Bird())
show(BlueBird())
print(BlueBird().parent())
