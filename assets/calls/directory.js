const identify = /^[0-9a-f]{32}$/;

export function attachDirectory(elements, actions) {
    const { api } = globalThis.occupationCallConfig;
    let identity = null;
    let snapshot = { rooms: [], lobby: [], invitations: [] };
    let selectedId = "";
    let resume = null;
    let refreshing = false;
    let refreshQueued = false;
    let acting = false;
    const element = id => elements[id];

    document.body.dataset.managed = "";
    element("directory").hidden = false;
    element("code-entry").hidden = true;
    element("room-details").hidden = false;
    element("service").hidden = false;
    element("intro").textContent = "Join a room or find an online colleague in the lobby.";
    actions.note("Choose a room to start or join a call.");

    function setService(state, text) {
        element("service").dataset.state = state;
        element("service").textContent = text;
    }

    function create(tag, text, className) {
        const node = document.createElement(tag);
        if (text)
            node.textContent = text;
        if (className)
            node.className = className;
        return node;
    }

    function action(label, handle, className) {
        const button = create("button", label, className);
        button.type = "button";
        button.addEventListener("click", handle);
        return button;
    }

    async function request(path, owner, method = "GET", body) {
        const headers = { Accept: "application/json", Authorization: "Bearer " + owner.accessToken };
        if (body !== undefined)
            headers["Content-Type"] = "application/json";
        const response = await fetch(new URL(path, api), {
            method, headers, credentials: "omit", cache: "no-store", redirect: "error",
            signal: AbortSignal.timeout(8000),
            body: body === undefined ? undefined : JSON.stringify(body)
        });
        if (!response.ok) {
            let message;
            try {
                const detail = await response.json();
                message = detail.error ?? detail.message;
            } catch {
                // Keep the fallback if the relay returned a non-JSON error.
            }
            const error = new Error(typeof message === "string" ? message : "The service could not complete the request.");
            error.status = response.status;
            throw error;
        }
        const content = await response.text();
        return content ? JSON.parse(content) : null;
    }

    function rooms() {
        const all = new Map(snapshot.rooms.map(room => [room.id, room]));
        for (const invitation of snapshot.invitations)
            if (!all.has(invitation.id))
                all.set(invitation.id, invitation);
        return [...all.values()];
    }

    function addMember(parent, user, buttons = []) {
        const row = create("div", "", "directory-row");
        const credentials = create("div");
        credentials.append(create("b", user.displayName || user.username || "Room participant"));
        if (user.username)
            credentials.append(create("small", user.username + (user.afk ? " · AFK" : "")));
        if (user.email)
            credentials.title = user.email;
        row.append(credentials);
        if (buttons.length) {
            const controls = create("div", "", "directory-person-actions");
            for (const button of buttons)
                button.disabled = acting;
            controls.append(...buttons);
            row.append(controls);
        }
        parent.append(row);
    }

    function matchesPerson(person, search) {
        return !search || [person.displayName, person.username, person.email].some(field =>
            field?.toLocaleLowerCase().includes(search));
    }

    function addRoomEntry(list, room, search) {
        const group = create("div");
        const invited = snapshot.invitations.some(invitation => invitation.id === room.id);
        const button = action("", () => { selectedId = room.id; draw(); }, "directory-room");
        button.append(create("span", room.name), create("small", invited ? "Invited" : room.locked ? "Locked" : "Open"));
        button.setAttribute("aria-current", String(room.id === selectedId));
        group.append(button);
        const people = (room.participants ?? []).filter(person => matchesPerson(person, search));
        if (people.length) {
            const members = create("div", "", "directory-room-members");
            for (const person of people)
                addMember(members, person);
            group.append(members);
        }
        list.append(group);
    }

    function roomStatus(room, current) {
        if (current === room.id)
            return "In this room";
        if (!identity?.email)
            return "Set your email in Settings to join";
        if (room.removed)
            return "Removed · new invitation required";
        if (room.full)
            return "Room full";
        if (room.locked)
            return room.canJoin ? "Locked · you have access" : "Locked · invitation required";
        return "Open room";
    }

    function draw() {
        const roomList = element("room-list");
        const lobby = element("lobby-list");
        const metadata = element("room-participants");
        const toolbar = element("room-actions");
        roomList.replaceChildren();
        lobby.replaceChildren();
        metadata.replaceChildren();
        toolbar.replaceChildren();
        element("directory-refresh").disabled = !identity || refreshing;
        element("lobby-search").disabled = !identity;
        element("create-room").hidden = !identity?.isAdmin;
        element("create-managed").disabled = acting;

        const roster = rooms();
        if (!selectedId || !roster.some(room => room.id === selectedId))
            selectedId = roster[0]?.id ?? "";
        const selected = roster.find(room => room.id === selectedId);
        const search = element("lobby-search").value.trim().toLocaleLowerCase();
        const visibleRooms = roster.filter(room => !search || room.name.toLocaleLowerCase().includes(search) ||
            room.participants?.some(person => matchesPerson(person, search)));
        for (const room of visibleRooms)
            addRoomEntry(roomList, room, room.name.toLocaleLowerCase().includes(search) ? "" : search);
        if (!visibleRooms.length) {
            const empty = !identity ? "Sign in to see rooms." : search ? "No matching rooms." : "No rooms available.";
            roomList.append(create("p", empty, "directory-empty"));
        }

        const online = snapshot.lobby.filter(person => matchesPerson(person, search));
        for (const person of online) {
            const mayInvite = selected?.canManage && person.id !== identity?.id;
            const button = mayInvite ? action("Invite", () => void change(
                "rooms/" + selected.id + "/invite", "POST", { userId: person.id },
                "Invitation sent to " + (person.displayName || person.username) + "."
            )) : null;
            addMember(lobby, person, button ? [button] : []);
        }
        if (online.length === 0)
            lobby.append(create("p", search ? "No matches." : "No people in the lobby.", "directory-empty"));

        element("room-title").textContent = selected?.name ?? "Choose a room";
        if (!selected) {
            element("room-summary").textContent = identity
                ? "Available rooms and invitations appear on the left."
                : "Sign in from Occupation to join a room.";
            return;
        }

        const current = actions.currentRoom();
        const status = roomStatus(selected, current);
        element("room-summary").textContent = status + " · " + (selected.participants?.length ?? 0) + " participants";
        if (selected.canJoin && current !== selected.id) {
            const join = action(current ? "Switch room" : "Join room", () => {
                if (identity) {
                    resume = null;
                    actions.join(selected, identity.accessToken);
                }
            }, "primary");
            toolbar.append(join);
        }
        if (selected.canManage) {
            const lock = action(selected.locked ? "Unlock" : "Lock", () => void change(
                "rooms/" + selected.id, "PATCH", { locked: !selected.locked },
                selected.locked ? "Room unlocked." : "Room locked."
            ));
            lock.disabled = acting;
            toolbar.append(lock);
        }
        for (const person of selected.participants ?? []) {
            const buttons = [];
            const isOwner = person.id === selected.ownerId;
            if (selected.canManage && person.id !== identity?.id &&
                (identity?.isAdmin || !isOwner && !person.isAdmin)) {
                buttons.push(action("Remove", () => void change("rooms/" + selected.id + "/kick", "POST", { userId: person.id },
                    "Participant removed.")));
            }
            if (selected.canAssignManagers && !isOwner && !person.isAdmin && !selected.managers?.includes(person.id)) {
                buttons.push(action("Make room admin", () => void change("rooms/" + selected.id + "/manager", "POST", { userId: person.id },
                    "Room administrator assigned.")));
            }
            addMember(metadata, person, buttons);
        }
        actions.refreshMediaNames();
    }

    async function refresh(withPresence = false) {
        const owner = identity;
        if (!owner) {
            draw();
            return;
        }
        if (refreshing) {
            refreshQueued = true;
            return;
        }

        refreshing = true;
        element("directory-refresh").disabled = true;
        try {
            if (withPresence)
                await request("presence", owner, "POST");
            const data = await request("directory", owner);
            if (owner !== identity)
                return;
            snapshot = {
                rooms: (data?.rooms ?? []).filter(room => identify.test(room.id)),
                lobby: (data?.lobby ?? []).filter(person => identify.test(person.id)),
                invitations: (data?.invitations ?? []).filter(room => identify.test(room.id))
            };
            setService("connected", "Service reachable");
            if (resume) {
                const pending = resume;
                resume = null;
                const room = pending.userId === owner.id && rooms().find(entry => entry.id === pending.roomId && entry.canJoin);
                if (room) {
                    selectedId = room.id;
                    actions.join(room, owner.accessToken, pending.microphoneEnabled === true);
                } else {
                    actions.note("The previous call room is no longer available to rejoin.");
                }
            }
        } catch (error) {
            if (owner !== identity)
                return;
            setService("error", error.status === 401 ? "Sign in again" : "Service unavailable");
            if (error.status === 401) {
                actions.signOut();
                snapshot = { rooms: [], lobby: [], invitations: [] };
            }
        } finally {
            refreshing = false;
            draw();
            if (refreshQueued) {
                refreshQueued = false;
                void refresh(true);
            }
        }
    }

    async function change(path, method, body, success) {
        const owner = identity;
        if (!owner || acting)
            return false;
        acting = true;
        draw();
        try {
            await request(path, owner, method, body);
            if (owner !== identity)
                return false;
            actions.note(success);
            await refresh();
            return true;
        } catch (error) {
            if (owner === identity)
                actions.note(error.message);
            return false;
        } finally {
            acting = false;
            draw();
        }
    }

    function updateIdentity() {
        const prior = identity;
        const incoming = globalThis.occupationNativeAuth;
        if (globalThis.occupationPendingResume) {
            resume = globalThis.occupationPendingResume;
            globalThis.occupationPendingResume = null;
        }
        if (incoming?.id === prior?.id && incoming?.accessToken === prior?.accessToken &&
            incoming?.email === prior?.email && incoming?.isAdmin === prior?.isAdmin) {
            if (resume && prior)
                void refresh(true);
            return;
        }
        identity = incoming?.accessToken && identify.test(incoming.id) ? incoming : null;
        if (identity?.id !== prior?.id) {
            actions.signOut();
            snapshot = { rooms: [], lobby: [], invitations: [] };
            selectedId = "";
        }
        setService("idle", identity ? "Checking service" : "Sign in to use the room directory");
        draw();
        if (identity)
            void refresh(true);
    }

    const heartbeat = setInterval(() => { if (identity) void refresh(true); }, 10000);
    window.addEventListener("pagehide", () => clearInterval(heartbeat), { once: true });
    window.addEventListener("occupation-session", updateIdentity);
    element("directory-refresh").addEventListener("click", () => void refresh(true));
    element("lobby-search").addEventListener("input", draw);
    element("create-managed").addEventListener("click", () => void change("rooms", "POST", {}, "Room created."));
    draw();
    updateIdentity();
    return {
        draw, refresh,
        participant: (roomId, userId) => rooms().find(room => room.id === roomId)
            ?.participants?.find(person => person.id === userId)
    };
}
