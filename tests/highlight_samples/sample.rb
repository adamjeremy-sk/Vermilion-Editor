# a comment
=begin
a longer comment
=end
require 'json'
module Sample
  class Thing < Struct.new(:one, :two)
    attr_reader :name
    LIMIT = 1_000
    def initialize(name = "text #{1 + 1}\n", *rest)
      @name, @@count, $global = name, 0b11, :"a symbol"
      rest.each { |x| puts x =~ /[a-z]+\/(\d)/i ? %w[a b] : nil }
      print <<~TEXT
        here #{name}
      TEXT
    end
  end
end
