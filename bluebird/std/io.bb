pub fn read_text(path: string) -> string | !IOError
    result = __read_file(path)
    if len(result) == 0 { throw IOError("cannot read file") }
    return result[0]

pub fn write_text(path: string, data: string) -> none | !IOError
    if not __write_file(path, data) { throw IOError("cannot write file") }

pub fn append_text(path: string, data: string) -> none | !IOError
    if not __append_file(path, data) { throw IOError("cannot append file") }

pub fn open(path: string, mode: string)
    return __open_file(path, mode)
