const crashModes = [...document.querySelectorAll("input[name=crash-report-sending]")];
const crashReportsWaitingGroup = document.querySelector("#crash-reports-waiting-group");
const crashReportsWaiting = document.querySelector("#crash-reports-waiting");
const crashReportsStatus = document.querySelector("#crash-reports-status");

function loadSettings(settings) {
    if (Object.hasOwn(settings, "crashReportSending")) {
        crashModes.forEach(mode => {
            mode.checked = mode.value === settings.crashReportSending;
        });
    }
}

crashModes.forEach(mode => {
    mode.addEventListener("change", () => ladybird.sendMessage("setCrashReportSending", mode.value));
});

document.querySelector("#review-crash-reports").addEventListener("click", () => {
    location.href = "about:crashes";
});

document.querySelector("#open-crash-reports").addEventListener("click", () => {
    crashReportsStatus.hidden = true;
    ladybird.sendMessage("showCrashReports");
});

document.addEventListener("WebUILoaded", () => {
    ladybird.sendMessage("loadCrashReportsWaiting");
});

document.addEventListener("WebUIMessage", event => {
    const { name, data } = event.detail;
    if (name === "loadSettings") {
        loadSettings(data);
    } else if (name === "crashReportsStatus") {
        crashReportsStatus.textContent = data;
        crashReportsStatus.hidden = !data;
    } else if (name === "crashReportsWaiting") {
        crashReportsWaiting.textContent = `${data} ${data === 1 ? "report" : "reports"} waiting`;
        crashReportsWaitingGroup.classList.toggle("hidden", data === 0);
    }
});
