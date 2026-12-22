require("Consoles");

name = "Test2"
if (consoleExists(name)) consoleClose(name);
if (!consoleExists(name)) consoleAdd(name);
consoleLoad(name, "testGetBrief.js");
//print(consoleDump());
print("This is the test console first report\n"); 
onConsoleResult(name, receive);
//print(consoleDump());
print("This is the test console second report\n"); 

function receive(result){
	print("In received\n");
//	print(consoleDump());
	print("This is the test console third report\n"); 	
	scriptResult(result.value);
	consoleClose(name);
	}

