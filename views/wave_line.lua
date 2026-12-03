-- Input: data.waveform is a one-dimensional array of normalized PCM samples.
-- Draw a smoothed PCM trace with the batched Lua canvas polyline primitive.
return {
  api_version = 1,
  bar_count = 0,
  render = function(ctx, canvas)
    local width = math.max(0, ctx.area.width or 0)
    local height = math.max(0, ctx.area.height or 0)
    local samples = ctx.data.waveform or {}
    local sample_count = #samples
    if width <= 0 or height <= 0 or sample_count == 0 then
      return
    end
    -- Match the line's point density to its visible width, with a firm upper
    -- bound so very wide displays do not create oversized paths.
    local target_count = math.max(2, math.min(256, math.floor(width / 3)))
    local count = math.min(sample_count, target_count)

    local center = height * 0.5
    local color = ctx.theme.colors.primary
    local has_signal = false
    for index = 1, sample_count do
      local sample = samples[index]
      if sample >= 0.005 or sample <= -0.005 then
        has_signal = true
        break
      end
    end
    if not has_signal then
      local baseline = ctx.data.stroke_width or
          math.min(3, math.max(1, math.min(width, height) * 0.012))
      canvas.rect(0, center - baseline * 0.5, width, baseline, color,
                  baseline * 0.5)
      return
    end

    local thickness = ctx.data.stroke_width or
        math.max(1, math.min(6, math.min(width, height) * 0.018))
    local subdivisions = width < 600 and 2 or 4
    if count > 1 and canvas.smooth_plot then
      canvas.smooth_plot(samples, thickness, color, subdivisions, count,
                         center, height * 0.44)
      return
    end

    local function sample_y(sample)
      local amplitude = math.max(-1, math.min(1, sample))
      return center - amplitude * height * 0.44
    end

    if count == 1 then
      canvas.line(0, sample_y(samples[1]), width, sample_y(samples[1]),
                  color, thickness)
      return
    end

    local function point(index)
      local bounded = math.max(1, math.min(count, index))
      local progress = (bounded - 1) / (count - 1)
      local sample_index = math.floor(progress * (sample_count - 1)) + 1
      return progress * width, sample_y(samples[sample_index])
    end
    if canvas.smooth_polyline then
      local controls = {}
      local floor = math.floor
      local amplitude = height * 0.44
      for index = 0, count - 1 do
        local progress = index / (count - 1)
        local sample = samples[floor(progress * (sample_count - 1)) + 1]
        if sample > 1 then sample = 1 end
        if sample < -1 then sample = -1 end
        controls[2 * index + 1] = progress * width
        controls[2 * index + 2] = center - sample * amplitude
      end
      canvas.smooth_polyline(controls, thickness, color, subdivisions)
      return
    end

    local path = {}
    for segment = 1, count - 1 do
      local x0, y0 = point(segment - 1)
      local x1, y1 = point(segment)
      local x2, y2 = point(segment + 1)
      local x3, y3 = point(segment + 2)
      for step = 0, subdivisions - 1 do
        local t = step / subdivisions
        local t2 = t * t
        local t3 = t2 * t
        local x = 0.5 * ((2 * x1) + (-x0 + x2) * t
            + (2 * x0 - 5 * x1 + 4 * x2 - x3) * t2
            + (-x0 + 3 * x1 - 3 * x2 + x3) * t3)
        local y = 0.5 * ((2 * y1) + (-y0 + y2) * t
            + (2 * y0 - 5 * y1 + 4 * y2 - y3) * t2
            + (-y0 + 3 * y1 - 3 * y2 + y3) * t3)
        path[#path + 1] = {x, y, color[1], color[2], color[3], color[4]}
      end
    end
    local x, y = point(count)
    path[#path + 1] = {x, y, color[1], color[2], color[3], color[4]}
    canvas.polyline(path, thickness)
  end,
}
