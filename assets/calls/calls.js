import { attachDirectory } from "./directory.js";

const config = globalThis.occupationCallConfig;
const elements = Object.fromEntries([...document.querySelectorAll("[id]")].map(element => [element.id, element]));
const sourceKinds = ["microphone", "camera", "screen"];
const transportKinds = ["audio", "video", "video"];
const legacyId = "guest";
const isRoomCode = value => /^[0-9a-f]{32}$/.test(value);
const localVideo = elements["local-preview"].querySelector("video");
const labels = {
    microphone: ["Turn on microphone", "Mute microphone", "Microphone muted.", "Microphone is on."],
    camera: ["Turn on camera", "Turn off camera", "Camera is off.", "Camera is on."],
    screen: ["Share screen", "Stop sharing", "Screen sharing stopped.", "You are sharing your screen."]
};
let session = null;
let directory = null;

function note(text) {
    elements["room-note"].textContent = text;
}

function connection(state, label) {
    elements.connection.dataset.state = state;
    elements.connection.textContent = label;
}

function active(call) {
    return session === call && call !== null;
}

function maintainsLink(call, link) {
    return active(call) && call.peers.get(link.id) === link;
}

function hasSender(call, kind) {
    return [...call.peers.values()].some(link => Boolean(link.senders[kind]));
}

function render() {
    const call = session;
    for (const kind of sourceKinds) {
        const enabled = Boolean(call?.tracks[kind]);
        const button = elements[kind];
        button.disabled = !call || call.pending.has(kind) || !enabled && !hasSender(call, kind);
        button.textContent = labels[kind][Number(enabled)];
        button.setAttribute("aria-pressed", String(enabled));
    }

    let remoteVisible = false;
    for (const link of call?.peers.values() ?? []) {
        const person = call.managed ? directory?.participant(call.roomId, link.id) : null;
        for (const kind of ["camera", "screen"]) {
            const visible = Boolean(link.players[kind].srcObject && link.remoteEnabled[kind]);
            const figure = link.players[kind].parentElement;
            figure.hidden = !visible;
            if (call.managed) {
                const label = figure.querySelector("figcaption");
                const username = person?.username ?? "";
                const displayName = person?.displayName || username || link.label;
                label.firstElementChild.textContent = displayName + (kind === "screen" ? " · shared screen" : " · camera");
                label.lastElementChild.textContent = username;
                label.lastElementChild.hidden = !username;
            }
            remoteVisible ||= visible;
        }
    }

    if (!call || call.peers.size === 0) {
        elements["remote-camera"].hidden = true;
        elements["remote-screen"].hidden = true;
    }
    const preview = call?.tracks.screen ?? call?.tracks.camera;
    if (localVideo.srcObject?.getVideoTracks()[0] !== preview)
        localVideo.srcObject = preview ? new MediaStream([preview]) : null;
    elements["local-preview"].hidden = !preview;
    elements.placeholder.hidden = remoteVisible;
    elements["room-code"].readOnly = Boolean(call);
    elements.join.disabled = Boolean(call);
    elements.create.disabled = Boolean(call);
    elements.leave.disabled = !call;
}

function send(call, message, target = null) {
    if (!active(call) || call.socket.readyState !== WebSocket.OPEN)
        throw new Error("The calling server disconnected.");
    if (target && call.managed)
        message.targetId = target;
    call.socket.send(JSON.stringify(message));
}

function makePlayers(call) {
    if (!call.managed) {
        return {
            microphone: elements["remote-audio"],
            camera: elements["remote-camera"].querySelector("video"),
            screen: elements["remote-screen"].querySelector("video")
        };
    }

    const audio = document.createElement("audio");
    audio.autoplay = true;
    elements["remote-audio"].before(audio);
    const players = { microphone: audio };
    for (const kind of ["screen", "camera"]) {
        const frame = document.createElement("figure");
        const video = document.createElement("video");
        const name = document.createElement("figcaption");
        name.className = "participant-label";
        name.append(document.createElement("b"), document.createElement("small"));
        video.playsInline = true;
        frame.hidden = true;
        frame.append(video, name);
        elements["local-preview"].before(frame);
        players[kind] = video;
    }
    return players;
}

function dropPeer(call, link) {
    call.peers.delete(link.id);
    clearTimeout(link.timeout);
    link.channel?.close();
    link.peer.close();
    for (const [kind, player] of Object.entries(link.players)) {
        player.srcObject = null;
        if (kind !== "microphone")
            player.parentElement.hidden = true;
        if (call.managed)
            (kind === "microphone" ? player : player.parentElement).remove();
    }
}

function stopAllMedia(call) {
    for (const track of Object.values(call.tracks))
        track.stop();
    call.tracks = {};
    elements["resume-audio"].hidden = true;
}

function leave(message, refresh = true) {
    const call = session;
    session = null;
    if (call) {
        for (const link of call.peers.values())
            dropPeer(call, link);
        stopAllMedia(call);
        clearTimeout(call.timeout);
        call.socket.close();
    }

    connection("idle", "Not in a room");
    note(message);
    render();
    if (refresh) {
        directory?.draw();
        if (call)
            void directory?.refresh();
    }
}

function updateMediaState(call, link) {
    if (link.channel?.readyState === "open")
        link.channel.send(JSON.stringify({
            camera: Boolean(call.tracks.camera),
            screen: Boolean(call.tracks.screen)
        }));
}

function configureDataChannel(call, link, channel) {
    link.channel = channel;
    channel.onopen = () => {
        if (maintainsLink(call, link))
            updateMediaState(call, link);
    };
    channel.onmessage = ({ data }) => {
        if (!maintainsLink(call, link) || typeof data !== "string" || data.length > 512)
            return;
        try {
            const state = JSON.parse(data);
            link.remoteEnabled = { camera: state.camera === true, screen: state.screen === true };
            render();
        } catch {
            note("A participant sent an unreadable camera update.");
        }
    };
}

function showRemoteTrack(call, link, event) {
    const index = link.peer.getTransceivers().indexOf(event.transceiver);
    const kind = sourceKinds[index];
    if (!kind)
        return;

    const player = link.players[kind];
    player.muted = kind !== "microphone";
    player.srcObject = new MediaStream([event.track]);
    player.play().catch(() => {
        if (maintainsLink(call, link))
            elements["resume-audio"].hidden = false;
    });
    render();
}

function iceServers() {
    const servers = [];
    if (config.stun)
        servers.push({ urls: config.stun });
    if (config.turn)
        servers.push({ urls: config.turn, username: config.turnUser, credential: config.turnPassword });
    return servers;
}

function joinedStatus(call) {
    if ([...call.peers.values()].some(link => link.peer.connectionState === "connected")) {
        connection("connected", "Connected");
    } else if (call.peers.size === 0) {
        connection("waiting", "Waiting");
    } else {
        connection("waiting", "Connecting");
    }
}

function linkFailed(call, link) {
    if (!maintainsLink(call, link))
        return;
    if (!call.managed) {
        leave("A media connection could not be established. This network may require a TURN relay.");
        return;
    }
    dropPeer(call, link);
    if (call.peers.size === 0)
        stopAllMedia(call);
    joinedStatus(call);
    note("A participant’s media connection failed. Their network may require a TURN relay.");
    render();
}

async function startPeer(call, id, initiator) {
    if (call.peers.has(id))
        return call.peers.get(id);
    const peer = new RTCPeerConnection({ iceServers: iceServers() });
    const link = { id, peer, channel: null, label: call.managed ? "Participant " + ++call.nextParticipant : "",
        players: makePlayers(call), candidates: [], senders: {}, remoteEnabled: {} };
    call.peers.set(id, link);
    link.timeout = setTimeout(() => linkFailed(call, link), 35000);
    peer.onicecandidate = ({ candidate }) => {
        if (!maintainsLink(call, link) || !candidate)
            return;
        try {
            send(call, { type: "candidate", candidate: candidate.toJSON() }, id);
        } catch (error) {
            leave(error.message);
        }
    };
    peer.onconnectionstatechange = () => {
        if (!maintainsLink(call, link))
            return;
        if (peer.connectionState === "connected") {
            clearTimeout(link.timeout);
            joinedStatus(call);
            note("You’re connected. Turn on your microphone, camera, or screen when ready.");
            if (call.resumeMicrophone && hasSender(call, "microphone")) {
                call.resumeMicrophone = false;
                void toggleMedia("microphone");
            }
        } else if (peer.connectionState === "failed") {
            linkFailed(call, link);
        } else if (peer.connectionState === "disconnected") {
            joinedStatus(call);
            note("A media connection was interrupted.");
        }
    };
    peer.ontrack = event => {
        if (maintainsLink(call, link))
            showRemoteTrack(call, link, event);
    };
    peer.ondatachannel = ({ channel }) => {
        if (maintainsLink(call, link) && channel.label === "media-state")
            configureDataChannel(call, link, channel);
        else
            channel.close();
    };
    if (initiator) {
        transportKinds.forEach((kind, index) => {
            const source = sourceKinds[index];
            const options = { direction: "sendrecv" };
            if (source === "screen")
                options.sendEncodings = [{ maxBitrate: 8_000_000, maxFramerate: 60 }];
            link.senders[source] = peer.addTransceiver(call.tracks[source] ?? kind, options).sender;
        });
        configureDataChannel(call, link, peer.createDataChannel("media-state"));
        await peer.setLocalDescription(await peer.createOffer());
        if (maintainsLink(call, link))
            send(call, { type: "description", description: peer.localDescription.toJSON() }, id);
    }
    joinedStatus(call);
    render();
    return link;
}

async function receive(call, message) {
    if (!active(call))
        return;

    if (message.type === "error")
        throw new Error(typeof message.message === "string" ? message.message : "The calling server rejected the request.");

    if (message.type === "joined" && call.managed) {
        clearTimeout(call.timeout);
        call.confirmed = true;
        joinedStatus(call);
        note("Joined " + call.roomName + ". Calls start with the microphone and camera off.");
        directory?.draw();
        for (const id of message.peers ?? [])
            if (typeof id === "string" && id && id !== message.selfId)
                await startPeer(call, id, true);
        void directory?.refresh();
        return;
    }
    if (message.type === "peer-joined" && call.managed && typeof message.peerId === "string") {
        await startPeer(call, message.peerId, false);
        void directory?.refresh();
        return;
    }
    if (message.type === "ready" && !call.managed) {
        await startPeer(call, legacyId, message.initiator === true);
        return;
    }

    const id = call.managed ? message.peerId : legacyId;
    let link = call.peers.get(id);
    if (message.type === "peer-left") {
        if (link)
            dropPeer(call, link);
        if (call.peers.size === 0) {
            stopAllMedia(call);
            note("The other participants left. Your microphone, camera, and screen share have stopped.");
        } else {
            note("A participant left the room.");
        }
        joinedStatus(call);
        render();
        void directory?.refresh();
        return;
    }
    if (!link && call.managed && typeof id === "string" &&
        (message.type === "description" && message.description?.type === "offer" || message.type === "candidate"))
        link = await startPeer(call, id, false);
    if (!link)
        return;

    const { peer } = link;
    try {
        if (message.type === "description") {
            await peer.setRemoteDescription(message.description);
            for (const candidate of link.candidates.splice(0))
                await peer.addIceCandidate(candidate);
            if (message.description.type === "offer") {
                const transceivers = peer.getTransceivers();
                if (transceivers.length !== sourceKinds.length ||
                    transceivers.some((entry, index) => entry.receiver.track.kind !== transportKinds[index]))
                    throw new Error("A participant is using an unsupported call client.");
                await Promise.all(transceivers.map(async (entry, index) => {
                    const kind = sourceKinds[index];
                    entry.direction = "sendrecv";
                    link.senders[kind] = entry.sender;
                    if (call.tracks[kind])
                        await entry.sender.replaceTrack(call.tracks[kind]);
                }));
                await peer.setLocalDescription(await peer.createAnswer());
                if (maintainsLink(call, link))
                    send(call, { type: "description", description: peer.localDescription.toJSON() }, id);
            }
            render();
        } else if (message.type === "candidate") {
            if (peer.remoteDescription)
                await peer.addIceCandidate(message.candidate);
            else if (link.candidates.length < 256)
                link.candidates.push(message.candidate);
        }
    } catch (error) {
        if (maintainsLink(call, link))
            linkFailed(call, link);
    }
}

function enterRoom(code, token = "", roomName = "", resumeMicrophone = false) {
    if (!isRoomCode(code)) {
        note(token ? "The selected room is invalid." : "Enter the 32-character invite code.");
        if (!token)
            elements["room-code"].focus();
        return;
    }
    if (session)
        leave("Switching rooms…", false);

    const socket = new WebSocket(config.signal);
    const call = {
        socket, managed: Boolean(token), roomId: code, roomName, confirmed: false, resumeMicrophone,
        peers: new Map(), tracks: {}, nextParticipant: 0, pending: new Set(), queue: Promise.resolve()
    };
    session = call;
    elements["room-code"].value = code;
    connection("waiting", "Connecting");
    note("Connecting to the calling server…");
    render();
    directory?.draw();
    call.timeout = setTimeout(() => {
        if (active(call))
            leave("The calling server did not respond. Check the server address and try again.");
    }, 12000);
    socket.onopen = () => {
        if (!active(call))
            return;
        send(call, token ? { type: "join", room: code, token } : { type: "join", room: code });
        if (!call.managed) {
            connection("waiting", "Waiting");
            note("Waiting for the other participant. Copy your invite code to share it.");
            clearTimeout(call.timeout);
        }
    };
    socket.onmessage = ({ data }) => {
        call.queue = call.queue.then(() => {
            if (active(call))
                return receive(call, JSON.parse(data));
        }).catch(error => {
            if (active(call))
                leave(error.message);
        });
    };
    socket.onclose = () => {
        if (active(call))
            leave("Could not stay connected to the calling server. Check the connection and try again.");
    };
}

function pickMedia(kind) {
    if (kind === "screen") {
        if (typeof navigator.mediaDevices?.getDisplayMedia !== "function")
            throw new Error("This WebView2 runtime does not expose Windows screen sharing.");
        return navigator.mediaDevices.getDisplayMedia({
            audio: false,
            video: { frameRate: { ideal: 60, max: 60 }, width: { ideal: 1920, max: 1920 }, height: { ideal: 1080, max: 1080 } },
            selfBrowserSurface: "exclude"
        });
    }
    if (!navigator.mediaDevices?.getUserMedia)
        throw new Error("Microphone and camera access are unavailable.");
    return navigator.mediaDevices.getUserMedia(kind === "camera"
        ? { video: { width: { ideal: 1280 }, height: { ideal: 720 } } }
        : { audio: { echoCancellation: true, noiseSuppression: true } });
}

async function syncTrack(call, kind) {
    const track = call.tracks[kind] ?? null;
    const links = [...call.peers.values()].filter(link => Boolean(link.senders[kind]));
    const results = await Promise.allSettled(links.map(link => link.senders[kind].replaceTrack(track)));
    for (const link of links)
        if (maintainsLink(call, link))
            updateMediaState(call, link);
    if (track && links.length && results.every(result => result.status === "rejected"))
        throw new Error("The selected device could not send media to the room.");
}

async function stopTrack(call, kind) {
    const track = call.tracks[kind];
    delete call.tracks[kind];
    track?.stop();
    await syncTrack(call, kind);
    render();
}

async function toggleMedia(kind) {
    const call = session;
    if (!call || call.pending.has(kind) || !call.tracks[kind] && !hasSender(call, kind))
        return;
    call.pending.add(kind);
    render();
    let selection;
    try {
        if (call.tracks[kind]) {
            await stopTrack(call, kind);
            if (active(call))
                note(labels[kind][2]);
            return;
        }

        selection = await pickMedia(kind);
        if (!active(call) || !hasSender(call, kind))
            return;
        const [track] = selection.getTracks();
        if (!track)
            throw new Error("The selected device did not return a media track.");
        if (kind === "screen")
            track.contentHint = "motion";

        call.tracks[kind] = track;
        try {
            await syncTrack(call, kind);
        } catch (error) {
            await stopTrack(call, kind);
            throw error;
        }
        if (!active(call) || call.tracks[kind] !== track)
            return;
        selection = null;
        track.onended = () => {
            if (active(call) && track === call.tracks[kind])
                void stopTrack(call, kind);
        };
        note(labels[kind][3]);
    } catch (error) {
        if (active(call))
            note(error.name === "NotAllowedError" ? "Media access was canceled or denied." : error.message);
    } finally {
        selection?.getTracks().forEach(track => track.stop());
        if (active(call)) {
            call.pending.delete(kind);
            render();
        }
    }
}

if (config.managed) {
    directory = attachDirectory(elements, {
        note, refreshMediaNames: render, currentRoom: () => session?.roomId,
        join: (room, token, resumeMicrophone) => {
            try {
                enterRoom(room.id, token, room.name, resumeMicrophone);
            } catch (error) {
                note(error.message);
            }
        },
        signOut: () => { if (session) leave("You signed out of the call.", false); }
    });
} else {
    elements.create.addEventListener("click", () => {
        const code = Array.from(crypto.getRandomValues(new Uint8Array(16)),
            byte => byte.toString(16).padStart(2, "0")).join("");
        try { enterRoom(code); } catch (error) { note(error.message); }
    });
    const joinEnteredCode = () => {
        try { enterRoom(elements["room-code"].value.trim().toLowerCase()); } catch (error) { note(error.message); }
    };
    elements.join.addEventListener("click", joinEnteredCode);
    elements["room-code"].addEventListener("keydown", event => {
        if (event.key === "Enter")
            joinEnteredCode();
    });
    elements.copy.addEventListener("click", async () => {
        const value = elements["room-code"].value;
        if (!isRoomCode(value)) {
            note("Start a room or enter an invite code first.");
            return;
        }
        try {
            await navigator.clipboard.writeText(value);
            note("Invite code copied.");
        } catch {
            elements["room-code"].focus();
            elements["room-code"].select();
            note("The invite code is selected. Press Ctrl+C to copy it.");
        }
    });
}

for (const kind of sourceKinds)
    elements[kind].addEventListener("click", () => void toggleMedia(kind));
elements.leave.addEventListener("click", () => leave("You left the room."));
elements["resume-audio"].addEventListener("click", async () => {
    try {
        const players = [...(session?.peers.values() ?? [])].flatMap(link => Object.values(link.players));
        await Promise.all(players.filter(player => player.srcObject).map(player => player.play()));
        elements["resume-audio"].hidden = true;
    } catch {
        note("Playback could not start.");
    }
});
globalThis.occupationCallsRestart = () => {
    if (!session?.managed || !session.confirmed)
        return null;
    const state = {
        roomId: session.roomId,
        microphoneEnabled: Boolean(session.tracks.microphone),
        userId: globalThis.occupationNativeAuth?.id
    };
    leave("The room is ready to rejoin after the update.", false);
    return state;
};
window.addEventListener("pagehide", () => leave("Call closed.", false));
render();
