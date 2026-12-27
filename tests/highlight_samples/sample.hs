{-# LANGUAGE OverloadedStrings #-}
-- | A comment
{- another {- inside -} still -}
module Main (main) where
import qualified Data.Map as M
data Tree a = Leaf | Node (Tree a) a deriving (Show, Eq)
main :: IO ()
main = do
  let n = 0x1F + 2.5 :: Double
  putStrLn $ "text\n" ++ show 'c' ++ (if n > 1 then "a" else "b")
