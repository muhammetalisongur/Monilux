#include <doctest.h>

#include "core/command.h"

using namespace monilux;
using Action = ShortcutStep::Action;

TEST_CASE("a command line becomes steps, in order") {
    const Command command = parse_command({"--monitor", "BenQ", "--set", "40", "--contrast", "60", "--down"});
    CHECK(command.error.empty());
    CHECK(command.monitor == "BenQ");
    REQUIRE(command.steps.size() == 3);
    CHECK(command.steps[0].action == Action::set);
    CHECK(command.steps[0].amount == 40);
    CHECK(command.steps[1].action == Action::contrast);
    CHECK(command.steps[2].action == Action::down);
    CHECK(command.steps[2].amount == 10);
}

TEST_CASE("dimming is a brightness below zero, words choose night light and theme") {
    const Command command = parse_command({"--dim", "30", "--night", "off", "--theme", "toggle", "--profile", "Film gecesi"});
    REQUIRE(command.steps.size() == 4);
    CHECK(command.steps[0].amount == -30);
    CHECK(command.steps[1].amount == 2);
    CHECK(command.steps[2].amount == 0);
    REQUIRE(command.profiles.size() == 1);
    CHECK(command.profiles[0] == "Film gecesi");
}

TEST_CASE("anything unclear does nothing at all") {
    using Arguments = std::vector<std::string>;
    for (const Arguments& wrong : {Arguments{}, {"--set"}, {"--set", "abc"}, {"--set", "101"}, {"--set", "-5"}, {"--set", "4x"},
                                   {"--night", "maybe"}, {"--monitor"}, {"--profile", ""}, {"--monitor", "A"}, {"set", "40"},
                                   {"--set", "40", "--what"}}) {
        const Command command = parse_command(wrong);
        CHECK_FALSE(command.error.empty());
        CHECK(command.steps.empty());
    }
    CHECK(parse_command({"--list"}).list);
    CHECK(parse_command({"--help"}).help);
}
