// ProxView in the bar: a server icon in the bar's own color while the
// Proxmox server is fine, the accent color under heavy load or with a failed
// service, and the urgent color when it is critical or can't be reached.
// A left click opens a small overview like Omarchy's own popups, a right
// click opens (or focuses) ProxView itself.

import QtQuick
import QtQuick.Controls
import Quickshell
import Quickshell.Io
import qs.Ui
import qs.Commons
import qs.Commons as Commons

Panel {
  id: root
  moduleName: "kushpaffer.proxview"
  ipcTarget: "kushpaffer.proxview"

  property var info: null
  property bool missing: false
  readonly property string level: missing ? "missing" : info && info.health ? info.health.level : "setup"
  readonly property bool online: !missing && !!info && info.online === true
  readonly property var nodes: online && info.nodes ? info.nodes : []
  readonly property var reasons: !missing && info && info.health ? info.health.reasons || [] : []
  readonly property var upses: online && info.upses ? info.upses : []
  // A power cut names itself rather than "under load".
  readonly property bool powerCut: reasons.some(function(r) { return r.code === "upsBattery" || r.code === "upsLow" })

  readonly property color fg: root.bar ? root.bar.foreground : Commons.Color.foreground
  readonly property color dim: Qt.darker(fg, 1.55)
  readonly property color urgent: Commons.Color.urgent
  readonly property color accent: Commons.Color.accent
  readonly property string fontFamily: root.bar ? root.bar.fontFamily : Style.font.family
  readonly property color ink: level === "critical" || level === "down" ? urgent : level === "busy" ? accent : fg

  Commons.Translations { id: strings; directory: Qt.resolvedUrl("i18n") }

  function num(v, d) { return Commons.I18n.formatNumber(v, d) }
  function temp(c, d) {
    const f = root.info && root.info.temperatureUnit === "F"
    return root.num(f ? c * 9 / 5 + 32 : c, d) + (f ? " °F" : " °C")
  }
  function gib(b) { return root.num(b / 1073741824, 1) }
  function pct(part, whole) { return whole > 0 ? part / whole * 100 : 0 }
  function duration(seconds) {
    const days = Math.floor(seconds / 86400), h = Math.floor(seconds % 86400 / 3600), m = Math.floor(seconds % 3600 / 60)
    if (days > 0) return strings.t("days").arg(root.num(days, 0)).arg(root.num(h, 0))
    if (h > 0) return strings.t("hours").arg(root.num(h, 0)).arg(root.num(m, 0))
    return strings.t("minutes").arg(root.num(m, 0))
  }
  function levelColor(l) {
    return l === "critical" || l === "down" ? urgent : l === "busy" ? accent : fg
  }

  function reasonText(r) {
    switch (r.code) {
    case "cpu": return strings.t("reason.cpu").arg(root.num(r.value, 0))
    case "memory": return strings.t("reason.memory").arg(root.num(r.value, 0))
    case "temperature": return strings.t("reason.temperature").arg(root.temp(r.value, 0))
    case "gpuTemperature": return strings.t("reason.gpuTemperature").arg(root.temp(r.value, 0))
    case "storage": return strings.t("reason.storage").arg(r.name).arg(root.num(r.value, 0))
    case "services": return strings.tn("reason.services", r.value).arg(root.num(r.value, 0))
    case "node": return strings.t("reason.node").arg(r.name)
    case "quorum": return strings.t("reason.quorum").arg(r.name)
    case "upsBattery": return r.value !== undefined ? strings.t("reason.upsBatteryCharge").arg(root.num(r.value, 0)) : strings.t("reason.upsBattery")
    case "upsLow": return strings.t("reason.upsLow")
    case "upsOverload": return strings.t("reason.upsOverload")
    case "upsReplace": return strings.t("reason.upsReplace")
    case "agent": return strings.t("reason.agent")
    case "auth": return strings.t("reason.auth")
    case "permission": return strings.t("reason.permission")
    case "certificate": return strings.t("reason.certificate")
    case "setup": return strings.t("reason.setup")
    }
    return strings.t("reason.unreachable")
  }

  // What kind of machine a node is: its model when the server's stats
  // script reports it, else its processor.
  function nodeKind(n) {
    if (n.hardware) return n.hardware
    return shortCpu(n.cpuModel || "")
  }
  // "AMD Ryzen 5 7640HS w/ Radeon 760M Graphics" → "AMD Ryzen 5 7640HS",
  // "Intel(R) Core(TM) i5-8500T CPU @ 2.10GHz" → "Intel Core i5-8500T".
  function shortCpu(model) {
    return model.replace(/\((R|TM)\)/g, "").replace(/\s+(w\/|with)\s.*$/i, "")
                .replace(/\s+CPU\b.*$/, "").replace(/\s+\d+-Core Processor$/i, "").replace(/\s+/g, " ").trim()
  }

  function upsText(u) {
    const parts = []
    if (u.charge >= 0) parts.push(root.num(u.charge, 0) + " %")
    parts.push(u.lowBattery ? strings.t("ups.low") : u.onBattery ? strings.t("ups.battery")
             : u.charging ? strings.t("ups.charging") : strings.t("ups.mains"))
    if (u.runtime >= 0) parts.push(root.duration(u.runtime))
    if (u.load >= 0) parts.push(strings.t("ups.load").arg(root.num(u.load, 0)))
    return parts.join(" · ")
  }

  function refresh() { if (!reader.running) reader.running = true }

  function openApp() {
    root.close()
    // Detached, since the app outlives this click.
    Quickshell.execDetached(["omarchy-launch-or-focus", "^proxview$", "uwsm-app -- proxview open"])
  }

  implicitWidth: button.implicitWidth
  implicitHeight: button.implicitHeight

  onOpenedChanged: if (opened) {
    refresh()
    Qt.callLater(function() { if (panel.loadedContent) panel.loadedContent.forceActiveFocus() })
  }

  // proxview prints its JSON even when the server is down (and exits 1
  // then), so stdout is read whatever the exit code. At most 4 MiB of it
  // is collected; the real line is a few KiB. 127 still means not installed.
  Process {
    id: reader
    command: ["sh", "-c", "command -v proxview >/dev/null || exit 127; proxview status --json | head -c 4194304"]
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

  // Every 15 s, and every 5 s while the overview is open.
  Timer {
    interval: root.opened ? 5000 : 15000
    running: true
    repeat: true
    triggeredOnStart: true
    onTriggered: root.refresh()
  }

  BarIconButton {
    id: button
    anchors.fill: parent
    bar: root.bar
    slotSize: Style.bar.statusSlot
    active: root.level === "critical" || root.level === "down"
    // No tooltip: the overview on click shows more.
    tooltipText: ""

    iconComponent: Component {
      ServerGlyph {
        width: 16
        height: 16
        ink: root.ink
        down: root.level === "down"
        // Not set up yet (or not installed): the bar's color, faded, since
        // a theme's muted color can look like a warning.
        opacity: root.level === "setup" || root.level === "missing" ? 0.45 : 1
      }
    }

    onPressed: function(b) {
      if (b === Qt.RightButton) root.openApp()
      else if (b === Qt.MiddleButton) root.refresh()
      else root.toggle()
    }
  }

  KeyboardPanel {
    id: panel
    anchorItem: button
    owner: root
    bar: root.bar
    open: root.opened
    focusTarget: panel.loadedContent
    contentWidth: panel.fittedContentWidth(Style.space(360))
    contentHeight: panel.fittedContentHeight(panel.loadedContentHeight, Style.space(620))

    content: PanelKeyCatcher {
      implicitHeight: column.implicitHeight
      anchors.fill: parent
      onActivateRequested: root.openApp()
      onCloseRequested: root.close()
      onTabRequested: function(direction) { root.switchPanel(direction) }
      onTextKey: function(t) {
        if (t === "r" || t === "R") root.refresh()
        else if (t === "o" || t === "O") root.openApp()
      }

      Flickable {
        id: flick
        anchors.fill: parent
        contentWidth: width
        contentHeight: column.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        interactive: contentHeight > height
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        Column {
          id: column
          width: flick.width
          spacing: Style.space(12)

          PanelHero {
            id: hero
            width: parent.width
            title: root.info && root.info.node ? root.info.node : "ProxView"
            detail: root.powerCut ? strings.t("level.powerCut") : strings.t("level." + root.level)
            meta: root.online ? "PVE " + (root.info.pveVersion || "–") + " · " + strings.t("up").arg(root.duration(root.info.uptime || 0))
                              : root.missing ? strings.t("missing") : ""
            foreground: root.fg
            fontFamily: root.fontFamily
            iconComponent: Component {
              ServerGlyph {
                width: Style.font.display
                height: Style.font.display
                ink: root.ink
                down: root.level === "down"
                opacity: root.level === "setup" || root.level === "missing" ? 0.45 : 1
              }
            }
            trailingControl: Component {
              PanelActionButton {
                visible: !root.missing
                iconText: "󰏌"
                tooltipText: strings.t("openApp")
                foreground: hero.foreground
                fontFamily: hero.fontFamily
                onClicked: root.openApp()
              }
            }
          }

          // Why it isn't green.
          Column {
            visible: root.reasons.length > 0
            width: parent.width
            spacing: Style.space(2)
            Repeater {
              model: root.reasons
              Text {
                required property var modelData
                width: column.width
                textFormat: Text.PlainText
                text: "⚠ " + root.reasonText(modelData)
                color: root.levelColor(modelData.level)
                font.family: root.fontFamily
                font.pixelSize: Style.font.bodySmall
                wrapMode: Text.WordWrap
              }
            }
          }

          Column {
            visible: root.online
            width: parent.width
            spacing: Style.space(10)

            Meter {
              label: strings.t("cpuLabel")
              value: root.online ? root.num(root.info.cpuPercent, 0) + " %"
                                   + (root.info.cpuTemp >= 0 ? " · " + root.temp(root.info.cpuTemp, 0) : "") : ""
              level: root.online ? root.info.cpuPercent / 100 : 0
            }
            Meter {
              label: strings.t("memoryLabel")
              value: root.online ? strings.t("memoryValue").arg(root.gib(root.info.memUsed)).arg(root.gib(root.info.memTotal))
                                   .arg(root.num(root.pct(root.info.memUsed, root.info.memTotal), 0)) : ""
              level: root.online ? root.pct(root.info.memUsed, root.info.memTotal) / 100 : 0
            }
            InfoPair {
              label: strings.t("vmsLabel")
              value: root.online ? strings.t("running").arg(root.num(root.info.vmsRunning, 0)).arg(root.num(root.info.vms, 0)) : ""
            }
            InfoPair {
              label: strings.t("containersLabel")
              value: root.online ? strings.t("running").arg(root.num(root.info.containersRunning, 0)).arg(root.num(root.info.containers, 0)) : ""
            }
            Repeater {
              model: root.upses
              InfoPair {
                required property var modelData
                label: root.upses.length > 1 ? strings.t("upsNamed").arg(modelData.name) : strings.t("upsLabel")
                value: root.upsText(modelData)
                valueColor: modelData.lowBattery || modelData.overload ? root.urgent
                          : modelData.onBattery ? root.accent : root.fg
              }
            }
          }

          PanelSeparator {
            visible: root.nodes.length > 0
            foreground: root.fg
          }

          Column {
            visible: root.nodes.length > 0
            width: parent.width
            spacing: Style.space(8)

            PanelSectionHeader {
              text: root.info && root.info.cluster
                    ? strings.t("cluster").arg(root.info.cluster.name)
                      + " · " + strings.t("nodesOnline").arg(root.num(root.nodes.filter(n => n.online).length, 0)).arg(root.num(root.nodes.length, 0))
                    : strings.t("standalone")
              foreground: root.fg
              fontFamily: root.fontFamily
            }

            Repeater {
              model: root.nodes
              NodeRow {
                required property var modelData
                node: modelData
              }
            }
          }

          Caption {
            text: root.level === "setup" ? strings.t("setupHint") : strings.t("popupHint")
          }
        }
      }
    }
  }

  // Two rack units with a light cut out of each; down draws the lower
  // light as an X so it reads without color too.
  component ServerGlyph: Canvas {
    id: glyph
    property color ink: root.fg
    property bool down: false
    onInkChanged: requestPaint()
    onDownChanged: requestPaint()
    onWidthChanged: requestPaint()
    onPaint: {
      const ctx = getContext("2d")
      ctx.reset()
      ctx.scale(width / 16, height / 16)
      ctx.fillStyle = glyph.ink
      ctx.strokeStyle = glyph.ink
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
      if (glyph.down) {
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

  component Caption: Text {
    width: parent ? parent.width : 0
    textFormat: Text.PlainText
    color: root.dim
    font.family: root.fontFamily
    font.pixelSize: Style.font.caption
    wrapMode: Text.WordWrap
  }

  component InfoPair: Item {
    property string label: ""
    property string value: ""
    property color valueColor: root.fg
    width: parent ? parent.width : 0
    implicitHeight: Math.max(labelText.implicitHeight, valueText.implicitHeight)
    Text {
      id: labelText
      anchors.left: parent.left
      textFormat: Text.PlainText
      text: parent.label
      color: root.fg
      opacity: 0.6
      font.family: root.fontFamily
      font.pixelSize: Style.font.bodySmall
    }
    Text {
      id: valueText
      anchors.right: parent.right
      textFormat: Text.PlainText
      text: parent.value
      color: parent.valueColor
      font.family: root.fontFamily
      font.pixelSize: Style.font.bodySmall
    }
  }

  // A label, its value, and a thin bar in the bar's colors: the accent
  // from 75 %, urgent from 90 %.
  component Meter: Column {
    id: meter
    property string label: ""
    property string value: ""
    property real level: 0
    width: parent ? parent.width : 0
    spacing: Style.space(4)
    InfoPair { label: meter.label; value: meter.value }
    Rectangle {
      width: parent.width
      height: Style.space(4)
      radius: height / 2
      color: Qt.rgba(root.fg.r, root.fg.g, root.fg.b, 0.12)
      Rectangle {
        width: parent.width * Math.max(0, Math.min(1, meter.level))
        height: parent.height
        radius: parent.radius
        color: meter.level >= 0.9 ? root.urgent : meter.level >= 0.75 ? root.accent : root.fg
      }
    }
  }

  // One node of the cluster: up or down, what it is, how busy.
  component NodeRow: Row {
    id: row
    property var node: ({})
    readonly property bool up: node.online === true
    width: parent ? parent.width : 0
    spacing: Style.space(8)
    opacity: up ? 1 : 0.7

    Rectangle {
      width: Style.space(7)
      height: width
      radius: width / 2
      anchors.verticalCenter: parent.verticalCenter
      color: row.up ? root.fg : root.urgent
      opacity: row.up ? 0.8 : 1
    }
    Column {
      width: row.width - x
      spacing: Style.space(1)
      Item {
        width: parent.width
        implicitHeight: nameText.implicitHeight
        Text {
          id: nameText
          anchors.left: parent.left
          textFormat: Text.PlainText
          text: row.node.name
          color: root.fg
          font.family: root.fontFamily
          font.pixelSize: Style.font.body
          font.bold: true
          width: Math.min(implicitWidth, parent.width - loadText.implicitWidth - localText.implicitWidth - Style.space(16))
          elide: Text.ElideRight
        }
        Text {
          id: localText
          visible: row.node.local === true
          anchors.left: nameText.right
          anchors.leftMargin: Style.space(8)
          anchors.baseline: nameText.baseline
          textFormat: Text.PlainText
          text: strings.t("thisNode")
          color: root.dim
          font.family: root.fontFamily
          font.pixelSize: Style.font.caption
        }
        Text {
          id: loadText
          anchors.right: parent.right
          anchors.baseline: nameText.baseline
          textFormat: Text.PlainText
          text: row.up ? strings.t("nodeLoad").arg(root.num(Math.max(0, row.node.cpuPercent), 0))
                         .arg(root.num(root.pct(row.node.memUsed, row.node.memTotal), 0))
                       : strings.t("level.down")
          color: row.up ? root.fg : root.urgent
          font.family: root.fontFamily
          font.pixelSize: Style.font.bodySmall
        }
      }
      Text {
        width: parent.width
        visible: text !== ""
        textFormat: Text.PlainText
        text: {
          const parts = []
          const kind = root.nodeKind(row.node)
          if (kind) parts.push(kind)
          if (row.up) parts.push(strings.t("guestsShort").arg(root.num(row.node.vmsRunning, 0)).arg(root.num(row.node.containersRunning, 0)))
          else if (row.node.ip) parts.push(row.node.ip)
          return parts.join(" · ")
        }
        color: root.dim
        font.family: root.fontFamily
        font.pixelSize: Style.font.caption
        elide: Text.ElideRight
      }
    }
  }
}
