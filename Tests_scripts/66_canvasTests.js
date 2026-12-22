// pan and zoom tests
var startView = OCPNgetCanvasView();
print(startView, "\n");
var startPosition = startView.centre;
var startPPM = startView.ppm;

var newPosition = OCPNgetPositionPV(startPosition, {bearing:045, distance: 20});
var newPPM = startPPM/4;	// zoom out

consolePark();

var choice = messageBox("The display centre should move NE 20nm and zoom out x4");

if (!choice) stopScript ("Cancelled");

OCPNcentreCanvas(newPosition, newPPM);
OCPNrefreshCanvas();

onSeconds(nextStep, 3);

function nextStep(){
	choice = messageBox("The display centre should next return to it's original position and scale");
	
	if (!choice) stopScript ("Cancelled");
	
	OCPNcentreCanvas(startPosition, startPPM);
	
	choice = messageBox("All OK?", "YesNo");
	scriptResult((choice == 2) ? "Canvas OK":"Canvas failed");
	}
