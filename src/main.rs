use std::fs::File;
use std::io::BufReader;
use std::env::args;

fn main() {
    let arguments: Vec<String> = args().collect();
    let file = File::open(arguments[1].clone());

    if 1==1 {
        let contents = file.unwrap();
        println!("{:?}", contents);
    } else {
        panic!("Error while opening file.");
    }
}
