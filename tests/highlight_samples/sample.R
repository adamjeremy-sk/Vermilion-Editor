# a comment
values <- c(1.5, 2L, NA, TRUE)
f <- function(x, ...) { if (is.null(x)) return("text\n") else x[["name"]] %in% values }
library(stats); x$name <- 'one'
