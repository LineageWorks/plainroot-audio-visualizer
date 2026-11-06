return {
  api_version = 1,
  render = function(ctx, canvas)
    local color = ctx.theme.dark and ctx.theme.colors.focus
        or ctx.theme.colors.error
    canvas.rect(1, 2, 12, 10, color)
  end,
}
