# out: alive!
# out: alive! 9999 30000
fn check()
    keep = "start"
    if true
        x = "alive" + "!"
        keep = ref x
    print(keep)
    a = [0]
    s = 0
    for i in 0..10000
        a[0] = i
        s = s + len("abc")
    print(keep,a[0],s)
check()
