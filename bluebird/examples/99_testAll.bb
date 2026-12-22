###
Author: LueWasHere
Date: 9/30/2025
Version: 1.0
BlueBird Version: 1.0.0
###

fn foo -> none # Supports defining functions without explicitly defining arguments
    print("Foo") # Also supports indentation as space definition

fn bar() { # Defining return value is also not required
    print("Bar!")

    return 1; # Semicolons optional
}

class Animal
    init() -> none { # none is technically not a type nor a value, simply a descriptor stating absence.
        # This is a keyword automatically given to any class and always accessible when in it's space.
        this.name = "Animal";
        
        # return 1 # Function is described as returning none, this will error
        return;
    }
    fn speak -> none { print("...") } # Brackets required on sameline definintion

class Dog {
    init(name)
        super(Animal);

        this.name = "Dog";

        return 0
        return "0" # This code is never reached, but if it were it would not cause errors as in the Animal class, as the return type of init is never stated

    fn speak { print("Woof!") } # Auto overide

    fn speak_name { print(this.name) }
}

Animal.speak() # Class function does not require class data so can be called

# Dog.speak_name() # Error, requires data

# doggy = Dog() # Error, init expects a value.
doggy = Dog("Max") # Create class, invokes the init method and returns the resulting object
d = Dog # Alias

foo()
bar() # Return value automatically ignored
_ = bar() # Though "_" acts as a throw away marker

# f() # Error, f not yet defined

fn y { print("y") }
fn z { print("z") }
fn f(x)
    if x { y() } # All code inside brackets brought into if's space
    z() # z() will execute outside of if but inside f's space

f(false)
f(true)

some_num: int32 = 0; # Type may be explicitly defined
some_other_num = -1; # But is not explicitly required

mut some_string = "Hello, World!"; # Mutable is the default stance for a variable, but can also be explicitly stated for clarity
imut some_other_string = "I'm a constant!"; # Imutable must be explicitly stated

new_variable = "";
new_variable = some_other_string; # Assigning with another variable will always copy the value
new_variable = ref some_other_string; # The "ref" keyword will make it a pointer to the value

fn what_does_mine_say(value) { # Technically expecting a string
    print(f"{value}! What does mine say?");
}

what_does_mine_say(true); # Doesn't cause errors, despite the function technically wanting a string value

fn whine(value: string) {
    print(f"{value}!!!");
}

# whine(true) # Will cause errors, as function explicitly states value as being a string

class PrivatesAndPublics
    pub epicValue = "Super rad value"; # Variables are always infered as public, even when pub keyword isn't used
    priv superSecretValue = "Nuh uh"; # Explicitly defined as private
    
    init {
        pub this.pubValue = "some value"; # Usage of "this" to assign new variables to the class is required inside a function
        throwAwayValue = 0; # this keyword not used, this value is tossed after the function is complete
    }

    priv fn somePrivateFunction {
        return "Hehe, all the secrets are mine!!";
    }

imut cantTouchMe = "I'm constant and can't be changed!";
mut imJustABill = "Sitting on capital hill waiting to be ratified..."; # Mutability is assumed, immutability must be explicitly defined

# cantTouchMe = ""; # Error

escp = "Haha! \"";
escp = 'haha! \'';
