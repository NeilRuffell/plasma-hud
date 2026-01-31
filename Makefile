BUILD_DIR := build

.PHONY: all build install uninstall clean

all: build

build:
	cmake -B $(BUILD_DIR) -DCMAKE_BUILD_TYPE=Release
	cmake --build $(BUILD_DIR)

install: build
	sudo cmake --install $(BUILD_DIR)
	systemctl --user daemon-reload
	systemctl --user enable kappmenuview-register.service
	systemctl --user restart kappmenuview-register.service
	kquitapp6 krunner 2>/dev/null || true

uninstall:
	systemctl --user disable kappmenuview-register.service 2>/dev/null || true
	systemctl --user stop kappmenuview-register.service 2>/dev/null || true
	sudo rm -f /usr/lib/qt6/plugins/kf6/krunner/krunner_appmenu.so
	sudo rm -f /usr/lib/krunner-appmenu/kappmenuview-register
	sudo rm -f /usr/lib/systemd/user/kappmenuview-register.service
	systemctl --user daemon-reload
	kquitapp6 krunner 2>/dev/null || true

clean:
	rm -rf $(BUILD_DIR)
