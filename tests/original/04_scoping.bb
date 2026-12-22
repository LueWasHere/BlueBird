fn f
    x = 0
    if x == 0 {
        y = 10
        print("inner", y)
    }
    print("outer", x)      # ok
    # y no longer accessible
f()
