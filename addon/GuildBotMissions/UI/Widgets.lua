-- Shared look and small widget builders, all made of stock 3.3.5 client art (dialog border,
-- tooltip-border insets, red panel buttons, quest-log highlights, LFG role icons, class icons).
-- Rule for every view: build frames and backdrops ONCE, then a refresh only changes texts,
-- colors, textures and visibility (SetBackdrop rebuilds textures).

local GBM = LibStub("AceAddon-3.0"):GetAddon("GuildBotMissions")

local UI = {}
GBM.UI = UI

UI.TEX = "Interface\\AddOns\\GuildBotMissions\\textures\\"
UI.BAR = "Interface\\TargetingFrame\\UI-StatusBar"

UI.GOLD   = { 1, 0.82, 0 }
UI.WHITE  = { 1, 1, 1 }
UI.GREEN  = { 0.1, 1, 0.1 }
UI.ORANGE = { 1, 0.5, 0.25 }
UI.RED    = { 1, 0.1, 0.1 }
UI.GREY   = { 0.5, 0.5, 0.5 }
UI.BORDER = { 0.6, 0.6, 0.6 }   -- inset border (tooltip edge), as in the interface options

-- Layout of the 900x640 window (dialog border ~12 px): left column (dungeons, party, info,
-- launch), right column (the active tab). Tabs hang below the window.
UI.LEFT_X, UI.LEFT_W = 20, 316
UI.RIGHT_X, UI.RIGHT_W = 348, 532

UI.DIALOG_BACKDROP = {
    bgFile = "Interface\\DialogFrame\\UI-DialogBox-Background",
    edgeFile = "Interface\\DialogFrame\\UI-DialogBox-Border",
    tile = true, tileSize = 32, edgeSize = 32,
    insets = { left = 11, right = 12, top = 12, bottom = 11 },
}
UI.INSET_BACKDROP = {
    bgFile = "Interface\\ChatFrame\\ChatFrameBackground",
    edgeFile = "Interface\\Tooltips\\UI-Tooltip-Border",
    tile = true, tileSize = 16, edgeSize = 16,
    insets = { left = 4, right = 4, top = 4, bottom = 4 },
}

function UI.SetColor(region, c)
    region:SetTextColor(c[1], c[2], c[3])
end

function UI.SetBorder(f, c)
    f:SetBackdropBorderColor(c[1], c[2], c[3], 1)
end

-- A font string using a stock font object (GameFontNormal = gold, GameFontHighlight = white...).
function UI.Text(parent, font, justify)
    local fs = parent:CreateFontString(nil, "OVERLAY", font or "GameFontNormal")
    fs:SetJustifyH(justify or "LEFT")
    return fs
end

-- A dark, grey-edged box (call once per frame).
function UI.Inset(parent, x, y, w, h, alpha)
    local p = CreateFrame("Frame", nil, parent)
    p:SetPoint("TOPLEFT", x, y)
    p:SetSize(w, h)
    p:SetBackdrop(UI.INSET_BACKDROP)
    p:SetBackdropColor(0, 0, 0, alpha or 0.5)
    UI.SetBorder(p, UI.BORDER)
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

-- A clickable list row: quest-log hover highlight, plus a selection bar shown by row:SetSelected.
function UI.Row(parent, w, h)
    local row = CreateFrame("Button", nil, parent)
    row:SetSize(w, h)
    row:SetHighlightTexture("Interface\\QuestFrame\\UI-QuestTitleHighlight", "ADD")
    row.selected = row:CreateTexture(nil, "BACKGROUND")
    row.selected:SetAllPoints(row)
    row.selected:SetTexture("Interface\\QuestFrame\\UI-QuestLogTitleHighlight")
    row.selected:SetBlendMode("ADD")
    row.selected:SetVertexColor(1, 0.82, 0, 0.6)
    row.selected:Hide()
    function row:SetSelected(on)
        if on then self.selected:Show() else self.selected:Hide() end
    end
    return row
end

-- The red panel button of the stock UI.
function UI.Button(parent, w, h, label)
    local b = CreateFrame("Button", nil, parent, "UIPanelButtonTemplate")
    b:SetSize(w, h)
    b:SetText(label)
    return b
end

-- Role icons of the dungeon finder (Interface\LFGFrame\UI-LFG-ICON-ROLES, 67 px cells on 256).
local ROLE_KEYS = { tank = "TANK", healer = "HEALER", dps = "DAMAGER" }
local ROLE_GRID = { TANK = { 1, 2 }, HEALER = { 2, 1 }, DAMAGER = { 2, 2 } }

local function RoleCoords(role)
    local key = ROLE_KEYS[role] or "DAMAGER"
    if GetTexCoordsForRole then return GetTexCoordsForRole(key) end
    local x, y, cell = ROLE_GRID[key][1], ROLE_GRID[key][2], 67 / 256
    return (x - 1) * cell, x * cell, (y - 1) * cell, y * cell
end

function UI.RoleIcon(parent, size, role)
    local t = parent:CreateTexture(nil, "ARTWORK")
    t:SetSize(size, size)
    t:SetTexture("Interface\\LFGFrame\\UI-LFG-ICON-ROLES")
    function t:SetRole(r) self:SetTexCoord(RoleCoords(r)) end
    t:SetRole(role)
    return t
end

-- Class icon of the character-creation sheet; hidden for an unknown class.
function UI.ClassIcon(parent, size)
    local t = parent:CreateTexture(nil, "ARTWORK")
    t:SetSize(size, size)
    t:SetTexture("Interface\\Glues\\CharacterCreate\\UI-CharacterCreate-Classes")
    function t:SetClass(classId)
        local token = GBM.ClassToken(classId)
        local c = token and CLASS_ICON_TCOORDS and CLASS_ICON_TCOORDS[token]
        if c then
            self:SetTexCoord(c[1], c[2], c[3], c[4])
            self:Show()
        else
            self:Hide()
        end
    end
    return t
end

-- Dungeon finder picture of a dungeon; the addon's own picture when the client has none.
function UI.SetDungeonTexture(t, d)
    local icon = d and d[5]
    if not (icon and t:SetTexture("Interface\\LFGFrame\\LFGIcon-" .. icon)) then
        t:SetTexture(UI.TEX .. "d" .. ((d and d[1]) or 0))
    end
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
