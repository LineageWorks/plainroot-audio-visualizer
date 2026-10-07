-- Draw several smooth traces whose amplitude follows the spectrum bins.
return {
  api_version = 1,
  render = function(ctx, canvas)
    local width = ctx.area.width
    local height = ctx.area.height
    local bars = ctx.data.bars or {}
    local bins = #bars
    local wave_count = math.max(1, math.min(4,
        math.floor((ctx.data.wave_count or 3) + 0.5)))
    if width <= 0 or height <= 0 or bins < 2 then
      return
    end

    local base = ctx.theme.colors.accent
    -- Curves are tessellated into rounded rectangle commands by the canvas.
    -- A slightly wider stroke keeps four traces within its per-frame budget.
    local thickness = math.max(5.0, height * 0.03)
    for wave = 1, wave_count do
      local color = {base[1], base[2], base[3], base[4] * (0.85 - wave * 0.08)}
      local baseline = height * 0.5
      local function point(index)
        local bounded = math.max(1, math.min(bins, index))
        local progress = (bounded - 1) / (bins - 1)
        local energy = math.max(0, math.min(1, bars[bounded] or 0))
        local cycles = 1.2 + wave * 0.045
        local phase = progress * math.pi * 2 * cycles + wave * 0.16
        local amplitude = height * (0.02 + energy * 0.13) * (0.92 + wave * 0.025)
        return progress * width, baseline + math.sin(phase) * amplitude
      end

      for index = 1, bins - 1 do
        local x0, y0 = point(index - 1)
        local x1, y1 = point(index)
        local x2, y2 = point(index + 1)
        local x3, y3 = point(index + 2)
        local tension = 1 / 6
        canvas.curve(x1, y1,
            x1 + (x2 - x0) * tension, y1 + (y2 - y0) * tension,
            x2 - (x3 - x1) * tension, y2 - (y3 - y1) * tension,
            x2, y2, color, thickness)
      end
    end
  end,
}
