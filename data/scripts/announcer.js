function create(){
	var obj = {
		// handles alerts and notifications with time limit to display 
		// use: announcer.alert("the message", timeout)
		//v 0.1
		
		doAlerts: true,
		notificationsLevel: -1,	// level of notifications (-1 to supress)
		
		index: 0,
		messages:{},	// structure of messages being displayed
		
		alerts(option){
			if (typeof option == "boolean"){
				if (!option && (this.notificationsLevel == -1)){
					throw(".alerts() cannot be false when notification level is false");
					}
				this.doAlerts = option;
				}
			else throw(".alerts() must be true or false");
			},
		notifications(level){
			if (typeof level == "boolean"){
				if(!this.level){
					if (!this.doAlerts) throw(".notifictios() cannot be false when  alerts is false");
					this.notificationsLevel = -1;
					}
				else throw(".notification() cannot be true");
				}
			else if (level >=0 && level <= 3) this.notificationsLevel = level;
			else throw(".notifications() invalid level: " + this.notificationsLevel);
			},
		add(message, forTime){
			var args = Array.prototype.slice.call(arguments);
			if (args.length != 2) throw("timedAlerts called with less tha 2 srgs");
			if ((typeof forTime != "number") || isNaN(forTime)) throw("timedAlerts 2nd arg must be time as number");
			message = argsToString(message);
			var id = this.index++;	// unique index		
			if (this.doAlerts){
				var timerId = onSeconds(this.timeUp, forTime, id);
				alert(message);
				}
			var guid = false;
			if (this.notificationsLevel >= 0){
				guid = OCPNraiseNotification(this.notificationsLevel, message, forTime);
				}
			// store message in array - note use of each index 
			this.messages[id] =  [timerId, message, this.doAlerts, guid];
			return id;
			},
		cancel(which){
			if (this.messages[which] != undefined){
				if (this.doAlerts){
					onSeconds(this.messages[which][0]); //cancel timer
					}
				var guid = this.messages[which][3];
				if (guid) OCPNackNotification(guid);
				this.update(which);
				}		
			},
		timeUp(which){	// need to find our self object without using our object name
			var obj = false;			
			for (var key in this) {
				var candidate = this[key];			
				if (candidate && typeof candidate === "object"
					&& candidate.messages !== undefined) {
					obj = candidate;
					break;
					}
				}			
			if (obj) obj.update(which);
			},
		update(which){ // update without entry which
			delete this.messages[which];	// delete expired message
			if (alert()){	// only if alert not dismissed
				alert(false); // replace with updated list of alerts
				for (var i in this.messages){
					if (this.messages[i][2]) alert(this.messages[i][1]);
					}
				}
			}
		};
	Object.defineProperties(obj, {
			index: { enumerable: false, writable: true },
			messages: { enumerable: false, writable: true }
			});
	return obj;
	};