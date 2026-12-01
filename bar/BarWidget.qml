// ProxView in the bar: a server icon in the bar's own color while the
// Proxmox server is fine, the accent color under heavy load or with a failed
// service, and the urgent color when it is critical or can't be reached.
// Hovering shows the numbers; a click opens (or focuses) ProxView.

import QtQuick
import Quickshell
import Quickshell.Io
import qs.Ui
import qs.Commons
import qs.Commons as Commons

BarWidget {
  id: root
  moduleName: "kushpaffer.proxview"

  property var info: null
  property bool missing: false
  readonly property string level: missing ? "missing" : info && info.health ? info.health.level : "setup"
  readonly property color fg: root.bar ? root.bar.foreground : Commons.Color.foreground

  Commons.Translations { id: strings; directory: Qt.resolvedUrl("i18n") }

  function num(v, d) { return Commons.I18n.formatNumber(v, d) }
  function gib(b) { return num(b / 1073741824, 1) }

  function reasonText(r) {
    switch (r.code) {
    case "cpu": return strings.t("reason.cpu").arg(num(r.value, 0))
    case "memory": return strings.t("reason.memory").arg(num(r.value, 0))
    case "temperature": return strings.t("reason.temperature").arg(num(r.value, 0))
    case "gpuTemperature": return strings.t("reason.gpuTemperature").arg(num(r.value, 0))
    case "storage": return strings.t("reason.storage").arg(r.name).arg(num(r.value, 0))
    case "services": return strings.tn("reason.services", r.value).arg(num(r.value, 0))
    case "agent": return strings.t("reason.agent")
    case "auth": return strings.t("reason.auth")
    case "permission": return strings.t("reason.permission")
    case "certificate": return strings.t("reason.certificate")
    case "setup": return strings.t("reason.setup")
    }
    return strings.t("reason.unreachable")
  }

  function tooltip() {
    if (missing)
      return strings.t("missing")
    const d = info
    if (!d)
      return "ProxView"
    const lines = []
    const state = strings.t("level." + level)
    lines.push("ProxView · " + (d.node || d.hostname || "Proxmox") + " · " + state)
    if (d.online) {
      let cpu = strings.t("cpu").arg(num(d.cpuPercent, 0))
      if (d.cpuTemp >= 0)
        cpu += " · " + num(d.cpuTemp, 0) + " °C"
      lines.push(cpu)
      lines.push(strings.t("memory").arg(gib(d.memUsed)).arg(gib(d.memTotal))
                 .arg(num(d.memTotal > 0 ? d.memUsed / d.memTotal * 100 : 0, 0)))
      const g = d.gpu || {}
      if (g.passthrough)
        lines.push(strings.t("gpuPassthrough"))
      else if (g.busy >= 0)
        lines.push(strings.t("gpu").arg(num(g.busy, 0)) + (g.temp >= 0 ? " · " + num(g.temp, 0) + " °C" : ""))
      lines.push(strings.t("guests").arg(num(d.vmsRunning, 0)).arg(num(d.vms, 0))
                 .arg(num(d.containersRunning, 0)).arg(num(d.containers, 0)))
    }
    const reasons = (d.health && d.health.reasons) || []
    for (const r of reasons)
      lines.push("⚠ " + reasonText(r))
    lines.push(strings.t("hint"))
    return lines.join("\n")
  }

  implicitWidth: button.implicitWidth
  implicitHeight: button.implicitHeight

  // proxview prints its JSON even when the server is down (and exits 1
  // then), so stdout is read whatever the exit code.
  Process {
    id: reader
    command: ["proxview", "status", "--json"]
    stdout: StdioCollector {
      waitForEnd: true
      onStreamFinished: {
        try {
          root.info = JSON.parse(String(text || "").trim().split("\n").pop())
          root.missing = false
        } catch (e) {
          root.info = null
        }
      }
    }
    onExited: function(code) { if (code === 127) root.missing = true }
  }

  Timer {
    interval: 15000
    running: true
    repeat: true
    triggeredOnStart: true
    onTriggered: if (!reader.running) reader.running = true
  }

  BarIconButton {
    id: button
    anchors.fill: parent
    bar: root.bar
    slotSize: Style.bar.statusSlot
    active: root.level === "critical" || root.level === "down"
    tooltipText: root.tooltip()

    iconComponent: Component {
      Canvas {
        id: icon
        width: 16
        height: 16
        readonly property color ink: root.level === "critical" || root.level === "down" ? Commons.Color.urgent
                                   : root.level === "busy" ? Commons.Color.accent
                                   : root.fg
        // Not set up yet (or not installed): the bar's color, faded, since
        // a theme's muted color can look like a warning.
        opacity: root.level === "setup" || root.level === "missing" ? 0.45 : 1
        onInkChanged: requestPaint()

        // Two rack units with a light cut out of each; down draws the
        // lower light as an X so it reads without color too.
        onPaint: {
          const ctx = getContext("2d")
          ctx.reset()
          ctx.fillStyle = icon.ink
          function unit(y) {
            ctx.beginPath()
            ctx.roundedRect(0.5, y, 15, 6.6, 1.6, 1.6)
            ctx.fill()
          }
          unit(1)
          unit(8.4)
          ctx.globalCompositeOperation = "destination-out"
          ctx.beginPath(); ctx.arc(3.9, 4.3, 1.25, 0, Math.PI * 2); ctx.fill()
          ctx.fillRect(7, 3.6, 6, 1.4)
          if (root.level === "down") {
            ctx.lineWidth = 1.4
            ctx.beginPath()
            ctx.moveTo(2.6, 10.4); ctx.lineTo(5.2, 13.0)
            ctx.moveTo(5.2, 10.4); ctx.lineTo(2.6, 13.0)
            ctx.stroke()
          } else {
            ctx.beginPath(); ctx.arc(3.9, 11.7, 1.25, 0, Math.PI * 2); ctx.fill()
          }
          ctx.fillRect(7, 11.0, 6, 1.4)
          ctx.globalCompositeOperation = "source-over"
        }
      }
    }

    onPressed: function(b) {
      // Detached, since the app outlives this click.
      Quickshell.execDetached(["omarchy-launch-or-focus", "^proxview$", "uwsm-app -- proxview open"])
      if (!reader.running) reader.running = true
    }
  }
}
