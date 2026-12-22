// Windows Firewall: is this exe allowed to hear other PCs on the network, and a one-click way to allow it.
#pragma once
namespace firewall {
enum class State { Checking, Open, Blocked };
void check();          // starts a look at the rules in the background
State state();
void ask();             // shows the Windows permission prompt, then checks again
bool asking();
bool declined();       // the last prompt was refused or changed nothing
int allow();           // the elevated half: `GoldenHour.exe --allow-network`
int report();          // prints the state, for tests
}
