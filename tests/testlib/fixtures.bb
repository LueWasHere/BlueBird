from testlib import test_case
from testlib import run_fixture_tests

fn setup(name)
    print("setup", name)
    if name == "unit setup" { throw IOError("setup failed") }
    return {"name": name, "fresh": true}

fn body(fixture)
    print("body", fixture["name"], fixture["fresh"])
    if fixture["name"] == "unit both" { throw TestError("body failed") }
    fixture["fresh"] = false

fn teardown(fixture)
    print("teardown", fixture["name"], fixture["fresh"])
    if fixture["name"] == "unit both" or fixture["name"] == "unit teardown"
        throw IOError("cleanup failed")

cases = [test_case("unit first", body), test_case("unit setup", body),
         test_case("unit both", body), test_case("unit teardown", body),
         test_case("unit later", body), test_case("skip", body)]
result = run_fixture_tests(cases, "unit ", setup, teardown)
print(result["passed"], result["failed"], result["skipped"])
