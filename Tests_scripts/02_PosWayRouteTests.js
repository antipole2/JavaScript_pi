// Position, waypoint and route confidence tester

log = false;
hadErrors = false;

var toIgnore = [];	// used to specify what to ignore
function compareObjects(name1, object1, name2, object2){
	var errorCount = 0;
	for (what in object1){
		if (toIgnore.indexOf(what) >= 0) {}	// is in ignore list
		else if ((typeof object1[what]) == "function"){}	// skip
		else if ((typeof object2[what]) == "undefined"){
			printOrange(what, " missing from ", name2, "\n");
			errorCount++;
			}
		else if ((typeof object1[what]) == "object"){
			errorCount += compareObjects(name1+"."+what, object1[what], name2+"."+what, object2[what]);
			}
		else if (object1[what] != object2[what]){
			printOrange(what, " does not match in\n", object1, "\n", object2, "\n\n");
			toIgnore.push(what);	// don't check next time
			errorCount++
			}
		}
	return errorCount;
	}

function doubleCompare(name1, object1, name2, object2){
	var errorCount = 0;
	errorCount += compareObjects(name1, object1, name2, object2);
	errorCount += compareObjects(name2, object2, name1, object1);
	return errorCount;
	}

function copyObject(what){
	return (JSON.parse(JSON.stringify(what)));
	}

/*
function compareWaypoints(waypoint1, waypoint2){
// compares two waypoints and displays any mismatches.
// returns true if error else false if OK
function display(attribute){
if (!displaying) printOrange("The following attributes of waypoints do not match:\n");
displaying = true;
printOrange(attribute, "\n");
}
if (log){
print(waypoint1, "\n");
print(waypoint2, "\n");
}
displaying = false;
if (waypoint1.position.latitude != waypoint2.position.latitude) display ("latitude");
if (waypoint1.position.longitude != waypoint2.position.longitude) display ("longitude");
if (waypoint1.markName != waypoint2.markName) display ("markName");
if (waypoint1.description != waypoint2.description) display ("description");
if (waypoint1.iconName != waypoint2.iconName) display ("iconName");
if (waypoint1.isVisible != waypoint2.isVisible) display ("isVisible");
if (waypoint1.creationDateTime != waypoint2.creationDateTime) display ("creationDateTime");
if (waypoint1.GUID != waypoint1.GUID) return ("GUID");  // omit this - too many issues with routes
if (waypoint1.nRanges != waypoint2.nRanges) display ("nRanges");
if (waypoint1.RangeRingSpace != waypoint2.RangeRingSpace) display ("RangeRingSpace");
if (waypoint1.RangeRingColour != waypoint2.RangeRingColour) display ("RangeRingColour");
if (waypoint1.isFreeStanding != waypoint2.isFreeStanding) display ("nRanges");
if (waypoint1.routeMembershipCount != waypoint2.routeMembershipCount) display ("routeMembershipCount");
if (waypoint1.hyperlinkList.length != waypoint2.hyperlinkList.length) return ("number of hyperlinks differs");
numberOfLinks = waypoint1.hyperlinkList.length;
if (numberOfLinks > 0){  // following loop hangs if no links (why?) so avoid
for (i = 0; i < numberOfLinks; i++){
if (waypoint1.hyperlinkList[i].description != waypoint2.hyperlinkList[i].description) display ("hyperlink[" + i + "].description differs");
if (waypoint1.hyperlinkList[i].link != waypoint2.hyperlinkList[i].link) display ("hyperlink[" + i + "].link differs");
}
}
if (displaying) print(waypoint1, "\n", waypoint2, "\n");
return displaying;
}
*/	
function compareRoutes(route1, route2){
	// compares two routes including their waypoints and displays any mismatches.
	// returns true if error else false if OK
	function display(attribute){
		if (!displaying) printOrange("The following attributes of routes do not match:\n");
		displaying = true;
		print(attribute, "\n");
		}
	displaying = false;
	
	if (route1.GUID != route2.GUID) display ("GUID");
	if (route1.name != route2.name) display ("name");
	if (route1.from != route2.from) display ("from");
	if (route1.to != route2.to) display ("to");
	if (route1.waypoints.length != route2.waypoints.length) return ("Number of waypoints does not match");
	toIgnore = ["GUID"];	// ignore routepoint GUIDs
	for (i = 0; i < route1.waypoints.length; i++){
		outcome = doubleCompare(route1.name, route1.waypoints[i], route2.name, route2.waypoints[i]);
		if (outcome) display("Waypoint " + i + " in routes does not match ");
		}
	toIgnore= [];
	return displaying;
	}

function compareTracks(track1, track2){
	// compares two tracks including their trackpoints and displays any mismatches.
	// returns true if error else false if OK
	function display(attribute){
		if (!displaying) printOrange("The following attributes of tracks do not match:\n");
		displaying = true;
		print(attribute, "\n");
		}
	displaying = false;
	if (track1.name != track2.name) display ("name");
	if (track1.from != track2.from) display ("from");
	if (track1.to != track2.to) display ("to");
	if (track1.waypoints.length != track2.waypoints.length) return ("Number of trackpoints does not match");
	for (i = 0; i < track1.waypoints.length; i++){
		if (track1.waypoints[i].position.latitude != track2.waypoints[i].position.latitude) display("Trackpoints "+ i + " latitudes do not match");
		if (track1.waypoints[i].position.longitude != track2.waypoints[i].position.longitude) display("Trackpoints " + i + " longitudes do not match");
		if (track1.waypoints[i].creationDateTime != track2.waypoints[i].creationDateTime) display("Trackpoints " + i + " creationDateTimes do not match");
		}
	return displaying;
	}

function report(message){
	printOrange(message, "\n");
	OK = false;
	}

function displayRoute(route){
	print("Route: ", route.name, " from: ", route.from, " to: ", route.to, "\n");
	for (i = 0; i < route.waypoints.length; i++) print(i, " ", route.waypoints[i], "\n");
	print("\n");
	}

presentTime = Math.round(new Date()/1000);	// present time in whole seconds
print("Present time: ", presentTime, "\n");

try {config = OCPNgetPluginConfig();}
catch(err){thow("This test script not for JavaScript plugin versions before v0.3");}
if (config.inHarness) throw("This tester script cannot be run in the harness");
print("JavaScript plugin v", config.PluginVersionMajor, ".", config.PluginVersionMinor, " Patch ", config.patch, " ", config.comment, "\n");

// 1: Position
print("\n*** Position tests ***\n");
try { Position = require("Position"); }
catch(err) {
	throw("Unable to load Position constructor from plugin library");
	}
if (typeof(Position) != "function") throw("Position did not load constructor function");
OK = true;
testPosition = new Position;
sentence = "$OCRMB,A,0.000,L,,UK-S:Y,5030.53000,N,00121.02000,W,0021.506,82.924,0.000,5030.530,S,00120.030,E,V,A*69";
testPosition.NMEAdecode(sentence,2);
if (testPosition.NMEA != "5030.53000,S,00120.03000,E") report("Position NMEA tests failed");
testPosition.latest();
if(testPosition.fixTime == 0) print("No fix since OpenCPN started - reporting last\n");
else print("Latest fix was at ", Date(testPosition.fixtime*1000), "\n");
print("Position ", testPosition.formatted, "\n");
nav = OCPNgetNavigation();
if (isNaN(nav.SOG)) print("Present navigational information not available\n");
else {
	print("SOG\t", nav.SOG, "\n");
	print("COG\t", nav.COG, "\n");
	print("HDT\t", nav.HDT, "\n");
	print("HDM\t", nav.HDM, "\n");
	print("variation\t", nav.variation, "\n");
	}
delete testPosition;
if (OK) printGreen("Position tests completed OK\n");
else {
	printOrange("Position tests completed with error(s)\n");
	hadErrors = true;
	}

// 2: Waypoints
print("\n*** Waypoint tests ***\n");
OK = true;
waypoints = OCPNgetWaypointGUIDs();
print(waypoints.length, " existing waypoints\n");
APRgpx = OCPNgetARPgpx();  // get Active Route Point as GPX
if (APRgpx.length > 0){
	waypointPart  = /<name>.*<\/name>/.exec(APRgpx);
	waypointName = waypointPart[0].slice(6, -7);
	print("Active waypoint is ", waypointName, "\n");
	}
else print("No active waypoint\n");
try {Waypoint = require("Waypoint");}
catch(err){
	throw("Unable to load waypoint contructor from plugin library");
	}
if (typeof(Waypoint) != "function") throw("Waypoint constructor did not load function");
testWaypoint = new Waypoint(0, -123.45);
testWaypoint.position.latitude = 12.345;
if (testWaypoint.position.NMEA != "1220.70000,N,12327.00000,W") throw("Waypoint NMEA attribute error");
testWaypoint.markName = "Test waypoint";
testWaypoint.description = "This waypoint is a temporary one for diagnostics";
testWaypoint.iconName = "anchor";
testWaypoint.creationDateTime = presentTime;
testWaypoint.nRanges = 0;
testWaypoint.rangeRingSpace = 1;
testWaypoint.iconDescription = "Anchor";
testWaypoint.isNameVisible = false;
testWaypoint.showRings = false;
testWaypoint.minScale = 200000;
testWaypoint.maxScale = 150000;
testWaypoint.useMinScale = true;
testWaypoint.arrivalRadius = 0.1;
testWaypoint.isFreeStanding = true;
testWaypoint.isActive = false;
testWaypoint.routeCount = 0;
testWaypoint.plannedSpeed = 5;
testWaypoint.estimatedDeparture = 1234567;
testWaypoint.tideStation = "Dover";

testWaypoint.rangeRingColour = "#FF0000";
// add some hyperlinks
var link1 = {description:"OpenCPN", link: "https://opencpn.org", type: ""};
var link2 = {description:"JavaScript user guide", link: "https://github.com/antipole2/JavaScript_pi/blob/master/JavaScript%20plugin%20user%20guide.pdf", type: ""};
testWaypoint.hyperlinkList.push(link1);
testWaypoint.hyperlinkList.push(link2);

try { GUID = testWaypoint.add();}
catch(error){ throw("Adding waypoint failed");}
testWaypoint.GUID = GUID;

print("\nReading back waypoint\n");
readWaypoint = new Waypoint();
try { // non-existant waypoint
	tryError = false;
	readWaypoint.get("abc");
	}
catch(error){
	tryError = true;
	}
if (!tryError) throw("Trying to read a non-existant waypoint succeeded !!");
try { readWaypoint.get(GUID); }
catch(error){ throw("Get existing waypoint failed");}

outcome = doubleCompare("test waypoint", testWaypoint, "read waypoint", readWaypoint);
if (outcome){
	report("Read-back of waypoint does not match original ");
	hadErrors += outcome;
	}

returnedTimeStamp = readWaypoint.creationDateTime;	// remember for use in Route tests because of OpenCPN bug
readWaypoint.description = readWaypoint.description + " (updated)";
readWaypoint.position.latitude = -10;
readWaypoint.position.longitude = 75;
readWaypoint.iconName = "diamond";
readWaypoint.iconDescription = "Diamond";
readWaypoint.markName = "Test waypoint updated";
readWaypoint.isVisible = !readWaypoint.isVisible
readWaypoint.hyperlinkList[0].description = "Updated";
try {readWaypoint.update();}
catch(error){ throw("Updating waypoint failed");}
print("\nReading back updated waypoint\n");
updatedWaypoint = new Waypoint();
try {updatedWaypoint.get(GUID); }
catch(error){ throw("Getting back updated waypoint failed");}
outcome = doubleCompare("read waypoint", readWaypoint, "updated waypoint", updatedWaypoint);
if (outcome){
	report("Read back of updated waypoint does not match original of updated waypoint");
	hadErrors += outcome;
	}
try {updatedWaypoint.delete();}
catch(error){ throw("Deleting the updated waypoint failed"); }
delete testWaypoint; delete readWaypoint; delete updatedWaypoint;
rawWaypoint = {position: {latitude:51,longitude:11}, markName:"Test mark"};
fullWaypoint = new Waypoint(rawWaypoint);
summaryShouldBe = "Mark Test mark is at 51° 0.000' N 011° 0.000' E";
if (fullWaypoint.summary() != summaryShouldBe){
	report("Constructing fullwaypoint failed: " + summaryShouldBe + " " +fullWaypoint.summary() + "\n");
	OK = false;
	}
if (OK) printGreen("Waypoint tests completed OK\n");
else {
	printRed("Waypoint tests completed with error(s)\n");
	hadErrors = true;
	}

// 3: Routes
print("\n*** Route tests ***\n");
OK = true;

try {Route = require("Route");}
catch(err){
	throw("Unable to load route contructor from plugin library");
	}
if (typeof(Route) != "function") throw("Route constructor did not load");

try { // delete non-exitant route
	tryError = false;
	OCPNdeleteRoute("aaa");
	}
catch(error) {tryError = true;}
if (!tryError) throw("Deleting non-existant route reports success!");

newRoute = new Route();
newRoute.name = "Constructed test";
newRoute.from = "Start place";
newRoute.to = "End place";
for (i = 0; i < 4; i++) { // construct some waypoints
	waypoint = new Waypoint();
	waypoint.markName = "TestWP" + i;
	waypoint.description = "Description of WP" + i;
	waypoint.position.latitude = 60 + i/10;
	waypoint.position.longitude = -1 - i/10
	waypoint.iconName = "circle";
	waypoint.creationDateTime = presentTime;
	waypoint.nRanges = 0;
	waypoint.rangeRingSpace = 1;
	waypoint.iconDescription = "Circle";	
	waypoint.isNameVisible = false;
	waypoint.showRings = false;
	waypoint.rangeRingColour = "#FF0000";
	waypoint.minScale = 200000;
	waypoint.maxScale = 150000;
	waypoint.useMinScale = true;
	waypoint.arrivalRadius = 0.1;
	waypoint.isFreeStanding = false;
	waypoint.isActive = false;
	waypoint.routeCount = 1;
	waypoint.plannedSpeed = 5;
	waypoint.estimatedDeparture = 1234567;
	waypoint.tideStation = "Dover";
	newRoute.waypoints.push(waypoint);
	}
try { GUID = newRoute.add();}
catch(error){throw("Failed to create new route")}
newRoute.GUID = GUID;
retrievedRoute = new Route;
try { retrievedRoute.get(GUID); }
catch(error) { throw("Failed to retrieve route");}
outcome = compareRoutes(newRoute, retrievedRoute);
if (outcome) {
	report("Retrieved route fails to match original ");
	print("\nnewRoute:\n"); displayRoute(newRoute);
	print("\nretrievedRoute:\n"); displayRoute(retrievedRoute);
	}
else print("Readback of route matched\n");

// we will now modify the retrieved route to test updating
retrievedRoute.name = "Changed route name";
retrievedRoute.from = "New from string";
retrievedRoute.to = "New to string";
retrievedRoute.waypoints[1].position.longitude += 1;	// shift position of existing routepoint
retrievedRoute.waypoints[1].position.latitude += -1;
// replace a route point
replacementWP = copyObject(retrievedRoute.waypoints[2]);
replacementWP.markName = "ReplacedMark";
replacementWP.description = "Replaced Description";
replacementWP.position.latitude = 50;
replacementWP.position.longitude = 3;
replacementWP.iconName = "anchor";
replacementWP.iconDescription = "Anchor";
routepointReplaced = 2;
replacedWpGUID = retrievedRoute.waypoints[routepointReplaced].GUID;
retrievedRoute.waypoints[routepointReplaced] = replacementWP;
print("Retrieved route updated:\n"); displayRoute(retrievedRoute);
try { retrievedRoute.update(); }
catch(error) {throw("Failed to update route");}
updatedRoute = new Route;
try { updatedRoute.get(GUID);}
catch(error) {throw("Failed to retrieve updated route");}
outcome = compareRoutes(retrievedRoute, updatedRoute);
if (outcome) {
	report("Retrieved updated route fails to match original ");
	print("\nupdated:\n"); displayRoute(retrievedRoute);
	print("\nreadback updated route:\n"); displayRoute(updatedRoute);
	}

// check that the routepoint removed from route has been deleted
tryError = false;
try { updatedRoute.get(replacedWpGUID);}
catch(error) {tryError = true;};
if (!tryError) {
	printRed("Replaced routepoint still exists as orphan\n");
	OK = false;
	}

updatedRoute.purgeWaypoints();
if (updatedRoute.waypoints.length) throw("Failed to purge waypoints from updatedRoute");
try { updatedRoute.delete();}
catch(error){ throw("Failed to delete route in OpenCPN");}
if (OK) printGreen("Route tests completed OK\n");
else {
	printRed("Route tests completed with error(s)\n");
	hadErrors = true;
	}


// 3: Tracks
print("\n*** Track tests ***\n");
OK = true;
try {Track = require("Track");}
catch(err){
	throw("Unable to load track contructor from plugin library");
	}
if (typeof(Track) != "function") throw("Track constructor did not load");
newTrack = new Track();
newTrack.name = "Constructed test";
newTrack.from = "Start place";
newTrack.to = "End place";
for (i = 0; i < 4; i++) { // construct some waypoints
	waypoint = new Waypoint();
	waypoint.markName = "TestWP" + i;
	waypoint.description = "Description of WP" + i;
	waypoint.position.latitude = 60 + i/10;
	waypoint.position.longitude = -1 - i/10
	waypoint.creationDateTime = presentTime - 86400 + i*60; // set to yesterday
	newTrack.waypoints.push(waypoint);
	}
// print("Track is:\n", newTrack, "\n\n");
GUID = newTrack.add();
if (!GUID) throw("Failed to create new track");
//newTrack.GUID = GUID;
retrievedTrack = new Track;
if (!retrievedTrack.get(GUID)){
	printOrange("Failed to retrieve track\n");
	OK = false;
	}
else {
	outcome = compareTracks(newTrack, retrievedTrack);
	if (outcome) {
		report("Retrieved track fails to match original ");
		print("\nnewTrack:\n", JSON.stringify(newTrack), "\n\n");
		print("\nretrievedTrack:\n", JSON.stringify(retrievedTrack), "\n\n");
		}
	retrievedTrack.name = "Changed track name";
	retrievedTrack.to = "New to string";
	retrievedTrack.waypoints[1].position.longitude += 1;
	if (!retrievedTrack.update()) throw("Failed to update track");
	updatedTrack = new Track;
	if (!updatedTrack.get(GUID)) throw("Failed to retrieve updated track");
	outcome = compareTracks(retrievedTrack, updatedTrack);	// compare works for tracks too
	if (outcome) {
		report("Retrieved updated track fails to match original ");
		print("\nretrievedTrack:\n", JSON.stringify(retrievedTrack), "\n\n");
		print("\nupdatedTrack:\n", JSON.stringify(updatedTrack), "\n\n");
		}
	updatedTrack.purgeWaypoints();
	if (updatedTrack.waypoints.length) throw("Failed to purge waypoints from updatedTrack");
	tryError = false;
	try{ updatedTrack.delete();}
	catch(err){tryError = true;}
	if (tryError) throw("Failed to delete track in OpenCPN");
	}
tryError = false;
try {OCPNdeleteTrack("aaa");}
catch(err){ tryError =  true;}
if (!tryError) throw("Deleting non-existant track reports success!");

// synthesise a track
var scale = 0.05;
track = new Track;
track.name = "Test track synthesised";
track.from = "Starting place";
track.to = "Ending place";
track.GUID = OCPNgetNewGUID();
numberRoutepoints = 5;
nextPosition = new Position(50.3, 0.5);	// SE of Isle of Wight

for (i = 0; i < numberRoutepoints; i++){
	routepoint = new Waypoint;
	rpPosition = new Position(nextPosition.latitude, nextPosition.longitude);
	routepoint.markName = "Rpt" + i;
	routepoint.iconName = "Circle";
	routepoint.position = rpPosition;
	routepoint.creationDateTime = presentTime - 86400 + i*60;
	nextPosition.latitude += Math.sin(i)*scale;
	nextPosition.longitude += 0.5;
	track.waypoints.push(routepoint);
	}

GUID = OCPNaddTrack(track);
track.GUID = GUID;

readbackTrack = OCPNgetTrack(track.GUID);
if (!readbackTrack) printOrange("Failed to read back track\n");
compareTracks(track, readbackTrack);

track.name = "Synthesised track updated";
track.from = "Starting place 2";
track.to = "Ending place 2";
track.waypoints[2].markName += "updated";
track.waypoints[2].position.latitude = 60;
track.waypoints[2].position.longitude = -1;
outcome = OCPNupdateTrack(track);

if (!outcome) printOrange("Failed to update track\n");
tryError = false;
try { OCPNdeleteTrack(track);}
catch(err){tryError = true;}
if (!tryError) printOrange("Failed to delete track\n");

if (OK) printGreen("Track tests OK\n");
else {
	printRed("Track tests completed with error(s)\n");
	hadErrors = true;
	}

scriptResult(hadErrors ? "Had errors":"Tests ran to completion");




