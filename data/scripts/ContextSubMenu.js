function contextSubMenu(){
	this.subMenu = [];
	this.add = function(call, menuName, order) {
		if (order == undefined) order = 0;
		if (typeof call !== 'function')
		throw("contextSubMenu first parameter must be callable");
		
		for (var i = 0; i < this.subMenu.length; i++) {
			if (menuName == this.subMenu[i].menuName)
			throw("contextSubMenu duplicate name " + menuName);
			}
		
		this.subMenu.push({call: call, menuName: menuName, order: order});
		// we want to sort on order but Duktape's sort is unstable
		// so equal orders may get sorted out of the order in which they were added
		// To avoid this we need to do a secondary sort on the order on which they were added - their original index
		this.subMenu = this.subMenu
		.map(function(item, index) {
				return {item: item, index: index};
				})
		.sort(function(a, b) {
				return (a.item.order - b.item.order) || (a.index - b.index);
				})
		.map(function(entry) {
				return entry.item;
				});
		};
	}