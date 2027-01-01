-- Shared look and small widget builders. Rule for every view: build frames and backdrops ONCE,
-- then a refresh only changes texts, colors and visibility (SetBackdrop rebuilds textures).

local GBM = LibStub("AceAddon-3.0"):GetAddon("GuildBotMissions")

local UI = {}
GBM.UI = UI

UI.TEX   = "Interface\\AddOns\\GuildBotMissions\\textures\\"
UI.WHITE = "Interface\\Buttons\\WHITE8X8"
UI.BAR   = "Interface\\TargetingFrame\\UI-StatusBar"
UI.FONT  = STANDARD_TEXT_FONT or "Fonts\\FRIZQT__.TTF"

UI.GOLD      = { 1, 0.82, 0 }
UI.GREEN     = { 0.45, 1, 0.45 }
UI.ORANGE    = { 1, 0.7, 0.3 }
UI.RED       = { 1, 0.45, 0.35 }
UI.GREY      = { 0.6, 0.6, 0.6 }
UI.BG_WINDOW = { 0.055, 0.047, 0.04, 0.98 }
UI.BG_PANEL  = { 0.085, 0.075, 0.065, 0.95 }
UI.BG_ROW    = { 0.10, 0.09, 0.08, 1 }
UI.BG_ACTIVE = { 0.36, 0.27, 0.05, 0.95 }
UI.BG_HOVER  = { 0.22, 0.17, 0.06, 1 }
UI.EDGE      = { 0.42, 0.33, 0.14, 1 }
UI.EDGE_GOLD = { 0.95, 0.74, 0.20, 1 }
UI.EDGE_BAD  = { 0.8, 0.25, 0.2, 1 }
UI.CLEAR     = { 0, 0, 0, 0 }

-- Layout of the 900x640 window: left column (dungeons, party, info, launch), right column (tabs).
UI.LEFT_X, UI.LEFT_W = 16, 320
UI.RIGHT_X, UI.RIGHT_W = 348, 536

function UI.SetColor(region, c)
    region:SetTextColor(c[1], c[2], c[3])
end

function UI.SetBackdropColors(f, bg, edge)
    f:SetBackdropColor(bg[1], bg[2], bg[3], bg[4] or 1)
    f:SetBackdropBorderColor(edge[1], edge[2], edge[3], edge[4] or 1)
end

-- One-pixel border and a flat background. Call once per frame.
function UI.Skin(f, bg, edge)
    f:SetBackdrop({ bgFile = UI.WHITE, edgeFile = UI.WHITE, edgeSize = 1,
        insets = { left = 1, right = 1, top = 1, bottom = 1 } })
    UI.SetBackdropColors(f, bg, edge)
end

function UI.Text(parent, size, color, justify)
    local fs = parent:CreateFontString(nil, "OVERLAY")
    fs:SetFont(UI.FONT, size, "")
    UI.SetColor(fs, color)
    fs:SetJustifyH(justify or "LEFT")
    return fs
end

function UI.Icon(parent, file, size)
    local t = parent:CreateTexture(nil, "ARTWORK")
    t:SetTexture(UI.TEX .. file)
    t:SetSize(size, size)
    return t
end

function UI.Panel(parent, x, y, w, h)
    local p = CreateFrame("Frame", nil, parent)
    p:SetPoint("TOPLEFT", x, y)
    p:SetSize(w, h)
    UI.Skin(p, UI.BG_PANEL, UI.EDGE)
    return p
end

-- A vertical scroll list; returns the scroll frame and its content frame (rows go in the content).
function UI.Scroll(name, parent, x, y, w, h)
    local sf = CreateFrame("ScrollFrame", name, parent, "UIPanelScrollFrameTemplate")
    sf:SetPoint("TOPLEFT", x, y)
    sf:SetSize(w, h)
    local content = CreateFrame("Frame", nil, sf)
    content:SetSize(w, 1)
    sf:SetScrollChild(content)
    return sf, content
end

function UI.Highlight(button)
    local hl = button:CreateTexture(nil, "HIGHLIGHT")
    hl:SetAllPoints(button)
    hl:SetTexture(1, 1, 1, 0.07)
    return hl
end

-- A flat gold-edged button. SetActive(true) keeps it lit (tabs).
function UI.Button(parent, w, h, label, size)
    local b = CreateFrame("Button", nil, parent)
    b:SetSize(w, h)
    UI.Skin(b, UI.BG_ROW, UI.EDGE_GOLD)
    b.text = UI.Text(b, size or 11, UI.GOLD, "CENTER")
    b.text:SetPoint("CENTER", 0, 0)
    b.text:SetText(label)
    function b:Restyle()
        local bg = self.active and UI.BG_ACTIVE or UI.BG_ROW
        self:SetBackdropColor(bg[1], bg[2], bg[3], bg[4])
    end
    function b:SetActive(on)
        self.active = on and true or false
        self:Restyle()
    end
    b:SetScript("OnEnter", function(self) self:SetBackdropColor(UI.BG_HOVER[1], UI.BG_HOVER[2], UI.BG_HOVER[3], 1) end)
    b:SetScript("OnLeave", function(self) self:Restyle() end)
    return b
end

-- Text for a Party.SlotProblem code.
function UI.ProblemText(code, value)
    local L = LibStub("AceLocale-3.0"):GetLocale("GuildBotMissions")
    if code == "offline" then return L.rsOffline end
    if code == "busy" then return L.rsBusy end
    if code == "level" then return L.rsLevel:format(value or 0) end
    if code == "role" then return L.rsRole:format(GBM.RoleLabel(value)) end
    return "?"
end
