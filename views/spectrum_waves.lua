-- Draw four traces from the Cava spectrum bins. The traces share a bottom
-- baseline and follow the same spectrum so they read as one layered shape.
return {
  api_version = 1,
  render = function(ctx, canvas)
    local width = ctx.area.width
    local height = ctx.area.height
    local spectrum = ctx.data.bars or {}
    local sample_count = #spectrum
    local wave_count = 4
    if width <= 0 or height <= 0 or sample_count < 2 then
      return
    end

    local baseline = height * 0.88
    local peak = 0
    for _, level in ipairs(spectrum) do
      peak = math.max(peak, math.max(0, math.min(1, level)))
    end
    local base = ctx.theme.colors.accent
    if peak < 0.005 then
      canvas.rect(0, baseline - 2, width, 4, base, 2)
      return
    end

    -- The analyzer currently supplies 24 bins. Bound point count if a
    -- future analyzer configuration provides a larger spectrum.
    local point_count = math.min(sample_count, 24)
    local thickness = math.max(2.0, height * 0.012)
    for wave = wave_count, 1, -1 do
      local alpha = 0.38 + (wave / wave_count) * 0.5
      local color = {base[1], base[2], base[3], base[4] * alpha}
      local scale = 0.52 + (wave / wave_count) * 0.48
      local function point(index)
        local bounded = math.max(1, math.min(point_count, index))
        local progress = (bounded - 1) / (point_count - 1)
        local sample_index = math.floor(progress * (sample_count - 1)) + 1
        local amplitude = math.max(0, math.min(1, spectrum[sample_index] or 0))
        return progress * width, baseline - amplitude * height * 0.76 * scale
      end

      for index = 1, point_count - 1 do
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
