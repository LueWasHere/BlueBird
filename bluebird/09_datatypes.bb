# Access to intX and floatX
# Access to unsigned variants through "U" prefix
# E.g. Uint32
Uint32 = 2,147,483,647;
Ufloat32 = 1.00002; # Unsigned floats??? Inconceivable!!!

# Access to string, char (must be explicitly used as both " and ' are used for strings)
some_char: char = 'A';
t_string = 'asdasdasd';

# Access to boolean, though all non-zero values are truthy.
some_bool: bool = false;
bool = true;