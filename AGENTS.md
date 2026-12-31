# Working on Nako Native

Keep the public library and galleries free of private data, application-specific behavior and local paths. Put code that calls an operating system or browser in Nako Platform and drawing in Nako Renderer. Keep only the app API, build targets and the code that joins the two here. Hosts still in `window/`, `mac-host`, `linux-host` and `web-host` are waiting to move, so add no new platform code to them. Keep component code independent of hosts. Change a dependency in its own repository before updating its pin here.

Use Blood 0.0.27. Follow the setup in README.md, run `blood check`, review `blood lint` for new findings and build the affected examples. Distinguish a cross-build from running on the target.
